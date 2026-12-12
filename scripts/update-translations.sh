#!/usr/bin/env bash
# Brings translations/*.ts up to date with the texts in src/, keeping what's translated.
# Runs in the build container, where the SDK's Qt tools are: make translations pipes it to
# pb shell. English keeps only its plural forms.
set -euo pipefail
lupdate=$PB_SDK_USR/local/qt6/bin/lupdate
export LD_LIBRARY_PATH=$PB_SDK_USR/local/qt6/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}
for ts in translations/pbookorbit_*.ts; do
    if [[ $ts == */pbookorbit_en.ts ]]; then
        "$lupdate" -locations relative -no-obsolete -pluralonly src -ts "$ts"
    else
        "$lupdate" -locations relative -no-obsolete src -ts "$ts"
    fi
done
