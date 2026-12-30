#!/usr/bin/env python3
"""Checkpoint F bench recorder. Standard library for offline logs; pyserial for USB.
Never use this experimental utility for patient recording. Files live on the PC.
"""
import argparse
import base64
import binascii
import json
import pathlib
import struct
import sys
import time
import wave
import zlib

RATE = 44100
MAX_SAMPLES = RATE * 30
MAX_FRAME = 10 + 12 + 512
PREFIX = b'REC1: '
REASONS = {1: 'user', 2: 'limit', 3: 'power', 4: 'capture_fault', 5: 'source_unavailable'}


def frame_from_line(line):
    if not line.startswith(PREFIX):
        return None
    if len(line) > 800:
        raise ValueError('oversized line')
    data = base64.b64decode(line[len(PREFIX):].strip(), validate=True)
    if not 14 <= len(data) <= MAX_FRAME + 4:
        raise ValueError('bad frame size')
    frame, crc = data[:-4], struct.unpack('<I', data[-4:])[0]
    if zlib.crc32(frame) != crc:
        raise ValueError('CRC mismatch')
    magic, version, kind, seq, length = struct.unpack('<2sBBIH', frame[:10])
    if magic != b'SS' or version != 1 or not seq or length != len(frame) - 10:
        raise ValueError('invalid SS frame')
    return kind, seq, frame[10:]


class Decoder:
    """One recording per instance, bounded by the advertised 30-second cap."""
    def __init__(self):
        self.session = None
        self.pcm = bytearray()
        self.next_seq = 1
        self.gaps = []
        self.bad_frames = 0
        self.sequence_gaps = 0
        self.end = None
        self.unexpected = False

    def fill_gap(self, index):
        current = len(self.pcm) // 2
        if not current <= index <= MAX_SAMPLES:
            raise ValueError('overlapping or out-of-range sample index')
        if current < index:
            self.gaps.append({'first_sample': current, 'sample_count': index - current})
            self.pcm.extend(bytes(2 * (index - current)))

    def feed(self, line):
        if self.end is not None:
            return
        try:
            frame = frame_from_line(line)
            if frame is None:
                return
            kind, seq, p = frame
            if self.session is None:
                if kind != 2 or seq != 1:
                    return
                header = json.loads(p)
                if (not isinstance(header, dict) or header.get('recording') is not True
                        or header.get('source') != 'raw_mono' or header.get('rate') != RATE
                        or header.get('bits') != 16 or header.get('channels') != 1
                        or header.get('max_seconds') != 30 or type(header.get('session')) is not int
                        or not 0 < header['session'] <= 0xffffffff):
                    raise ValueError('unexpected start metadata')
                self.session = header['session']
                self.next_seq = 2
                return
            if kind == 2:
                self.unexpected = True
                return
            if kind not in (4, 5) or seq < self.next_seq:
                raise ValueError('unexpected frame type or sequence')
            if kind == 4:
                if not 14 <= len(p) <= 524 or (len(p) - 12) % 2:
                    raise ValueError('bad audio length')
                session, first = struct.unpack('<IQ', p[:12])
                count = (len(p) - 12) // 2
                if session != self.session or first + count > MAX_SAMPLES:
                    raise ValueError('bad audio session or length')
                self.fill_gap(first)
                self.pcm.extend(p[12:])
            else:
                if len(p) != 28:
                    raise ValueError('bad end size')
                session, total, dropped, faults, reason = struct.unpack('<IQQIB3x', p)
                if (session != self.session or total > MAX_SAMPLES or dropped > total
                        or reason not in REASONS or p[25:] != b'\0\0\0'):
                    raise ValueError('bad end metadata')
                self.fill_gap(total)
                self.end = {'total_samples': total, 'device_queue_dropped_samples': dropped,
                            'capture_faults': faults, 'reason': REASONS[reason]}
            self.sequence_gaps += seq - self.next_seq
            self.next_seq = seq + 1
        except (ValueError, TypeError, UnicodeError, AttributeError, binascii.Error, struct.error):
            self.bad_frames += 1

    def report(self):
        missing = sum(g['sample_count'] for g in self.gaps)
        complete = bool(self.session is not None and self.end and self.pcm and not missing
                        and not self.bad_frames and not self.sequence_gaps and not self.unexpected
                        and not self.end['device_queue_dropped_samples'] and not self.end['capture_faults']
                        and self.end['reason'] in ('user', 'limit'))
        return {'session': self.session, 'sample_rate': RATE, 'bits': 16, 'channels': 1,
                'source': 'raw_mono', 'samples_in_wav': len(self.pcm) // 2,
                'received_samples': len(self.pcm) // 2 - missing,
                'missing_samples_zero_filled': missing, 'missing_ranges': self.gaps,
                'bad_frames': self.bad_frames, 'missing_frame_sequences': self.sequence_gaps,
                'unexpected_new_session': self.unexpected, 'end': self.end,
                'complete': complete, 'unknown_tail': self.end is None,
                'note': 'Zero-filled gaps are placeholders, not measured silence. Unknown DMA losses cannot be reconstructed. Bench only; not a clinical recording.'}

    def write(self, out):
        if self.session is None:
            raise ValueError('no valid recording start found; no WAV written')
        out = pathlib.Path(out)
        sidecar = out.with_suffix(out.suffix + '.json')
        if out.exists() or sidecar.exists():
            raise FileExistsError('refusing to overwrite recording or report')
        with wave.open(str(out), 'wb') as w:
            w.setnchannels(1); w.setsampwidth(2); w.setframerate(RATE); w.writeframes(self.pcm)
        sidecar.write_text(json.dumps(self.report(), indent=2) + '\n', encoding='utf-8')
        return self.report()


def live(port, seconds, decoder):
    try:
        import serial
    except ImportError as exc:
        raise RuntimeError('USB capture requires pyserial (pip install pyserial); offline decode needs no dependency') from exc
    # Do not deliberately reset board; some USB bridges/drivers toggle lines on open.
    dev = serial.Serial(port=None, baudrate=2000000, timeout=.2, write_timeout=1)
    dev.dtr = False; dev.rts = False; dev.port = port
    with dev:
        dev.reset_input_buffer()
        print('Bench only: verify mic enabled, demo/test disabled, no patient, then press Enter.', file=sys.stderr)
        input()
        dev.write(b'REC START\n')
        deadline = time.monotonic() + seconds
        stop_at = None
        hard_limit = deadline + 5
        pending = bytearray()
        discard_line = False
        try:
            while decoder.end is None and time.monotonic() < hard_limit:
                now = time.monotonic()
                if now >= deadline and stop_at is None:
                    dev.write(b'REC STOP\n'); stop_at = now
                # Bulk reads avoid the per-byte overhead of read_until at 2 Mbaud.
                chunk = dev.read(min(4096, max(1, dev.in_waiting)))
                while chunk and decoder.end is None:
                    piece, sep, chunk = chunk.partition(b'\n')
                    if not discard_line:
                        pending.extend(piece)
                        if len(pending) > 1024:
                            decoder.bad_frames += 1
                            pending.clear()
                            discard_line = True
                    if sep:
                        if not discard_line:
                            decoder.feed(bytes(pending) + b'\n')
                        pending.clear()
                        discard_line = False
        finally:
            if decoder.end is None:
                try: dev.write(b'REC STOP\n')
                except Exception: pass


def main():
    p = argparse.ArgumentParser(description=__doc__)
    source = p.add_mutually_exclusive_group(required=True)
    source.add_argument('--log', type=pathlib.Path, help='saved USB text log (offline decoding)')
    source.add_argument('--port', help='serial port for experimental live capture, e.g. COM5')
    p.add_argument('--seconds', type=int, default=5, choices=range(1, 31), metavar='1..30')
    p.add_argument('--out', type=pathlib.Path, required=True, help='new WAV path')
    args = p.parse_args()
    d = Decoder()
    try:
        if args.log:
            with args.log.open('rb') as f:
                for line in f:
                    d.feed(line)
                    if d.end is not None: break
        else:
            try: live(args.port, args.seconds, d)
            except KeyboardInterrupt: pass
            except Exception as e:
                if d.session is None: raise
                print(f'USB interrupted: {e}', file=sys.stderr)
        report = d.write(args.out)
        print(json.dumps(report, indent=2))
        return 0 if report['complete'] else 2
    except (OSError, ValueError, RuntimeError) as e:
        print(f'Recording error: {e}', file=sys.stderr); return 1


if __name__ == '__main__':
    sys.exit(main())
