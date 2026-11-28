#!/bin/sh
# Autopilot runs of every baked service -> docs/runs/ (report cards, per-stop CSV summaries, 10 s track CSVs).
# Run from simcli/: sh scripts/t4_runs.sh
# T4: IC 93/183/142; T9: both JKV info modes (<id>_* = realistic, <id>_helpful_* = -jkv helpful);
# T16: all services in data/services (6 IC + 3 Sm5 commuter), plus <id>_flat_report.txt = -apflat (the autopilot
# ignores the timetable and runs at the limits: what arriving minutes early scores).
set -e
OUT=../docs/runs
for f in ../data/services/*.svc; do
    s=$(basename $f .svc)
    ./simcli -svc $f -autopilot -report -summary $OUT/${s}_summary.csv -csv $OUT/${s}_track.csv -every 600 > $OUT/${s}_report.txt
    ./simcli -svc $f -autopilot -jkv helpful -report -summary $OUT/${s}_helpful_summary.csv \
             -csv $OUT/${s}_helpful_track.csv -every 600 > $OUT/${s}_helpful_report.txt
    ./simcli -svc $f -autopilot -apflat -report > $OUT/${s}_flat_report.txt
    echo "$s: $(grep '^Score' $OUT/${s}_report.txt | sed 's/Score: //')  $(grep '^hash' $OUT/${s}_report.txt)"
    echo "$s helpful: $(grep '^Score' $OUT/${s}_helpful_report.txt | sed 's/Score: //')  $(grep '^hash' $OUT/${s}_helpful_report.txt)"
    echo "$s flat: $(grep '^Score' $OUT/${s}_flat_report.txt | sed 's/Score: //')"
done
