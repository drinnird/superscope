#!/bin/sh
set -eu
cd "$(dirname "$0")"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
for t in logic bt_peers bt_wizard native_volume settings_backend settings_store standard_pipeline companion_frame companion_command companion_endpoint companion_session companion_link companion_usb_lab companion_pair_gate mic_pipeline record_stream mic_power live_spectrum live_visual acoustic_analysis; do
  g++ -std=c++17 -Wall -Wextra -Werror -Iinclude "tests/${t}_test.cpp" -o "$work/$t"
  "$work/$t"
done
g++ -std=c++17 -Wall -Wextra -Werror -Iarchive/bt-compat-v0.2.12 archive/bt-compat-v0.2.12/bt_compat_test.cpp -o "$work/bt_compat_archived"
"$work/bt_compat_archived"
g++ -std=c++17 -Wall -Wextra -Werror -Iinclude -Itests/fake_sdk tests/companion_spp_lab_test.cpp -o "$work/spp_lab"
"$work/spp_lab"
"$work/record_stream" "$work/record-fixture.log"
PYTHONDONTWRITEBYTECODE=1 python3 tests/record_usb_test.py "$work/record-fixture.log"
python3 tests/check_schema.py

python3 tests/bench_package_test.py
g++ -std=c++11 -Wall -Wextra -Werror -O2 -Iinclude tools/analysis_replay.cpp -o "$work/analysis_replay"
python3 tests/analysis_replay_test.py "$work/analysis_replay"
