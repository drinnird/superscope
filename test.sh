#!/bin/sh
set -eu
cd "$(dirname "$0")"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
for t in logic native_volume settings_backend companion_frame companion_command companion_endpoint companion_session companion_link companion_usb_lab companion_pair_gate mic_pipeline record_stream mic_power live_spectrum; do
  g++ -std=c++17 -Wall -Wextra -Werror -Iinclude "tests/${t}_test.cpp" -o "$work/$t"
  "$work/$t"
done
g++ -std=c++17 -Wall -Wextra -Werror -Iinclude -Itests/fake_sdk tests/companion_spp_lab_test.cpp -o "$work/spp_lab"
"$work/spp_lab"
"$work/record_stream" "$work/record-fixture.log"
PYTHONDONTWRITEBYTECODE=1 python3 tests/record_usb_test.py "$work/record-fixture.log"
python3 tests/check_schema.py

python3 tests/bench_package_test.py
