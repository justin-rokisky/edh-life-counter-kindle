#!/usr/bin/env bash
# Everything, in order. Safe to re-run: each step skips work already done.
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

echo "######################################################################"
echo "# Kindle Touch life counter — full build"
echo "#"
echo "# Step 1 of 4 (toolchain) takes 30-60 minutes and prints little."
echo "# That is normal. Do not interrupt it."
echo "######################################################################"
echo

started=$(date +%s)

"$HERE/build-toolchain.sh"
"$HERE/build-fbink.sh"
"$HERE/build-app.sh"

echo
echo "######################################################################"
echo "# Verification"
echo "######################################################################"
"$HERE/verify.sh"
rc=$?

elapsed=$(( $(date +%s) - started ))
echo
printf 'Total time: %dm %ds\n' $((elapsed / 60)) $((elapsed % 60))
exit $rc
