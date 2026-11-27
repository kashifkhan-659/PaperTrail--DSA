#!/bin/sh
#Builds everything, runs the unit tests, then every script, comparing its output with the expected file
cd "$(dirname "$0")/.." || exit 1

make_command=make
command -v make > /dev/null 2>&1 || make_command=mingw32-make
$make_command papertrail unit || exit 1

status=0
./unit_tests || status=1

#Allocation counts differ per build; only "0 live" has to match, anything else stays and fails the diff
normalise='s/^allocations: [0-9]+ made, [0-9]+ freed, 0 live$/allocations: N made, N freed, 0 live/'

mkdir -p tests/out
passed=0
failed=0
for script in tests/scripts/*.txt
do
    [ -e "$script" ] || continue
    name=$(basename "$script" .txt)
    ./papertrail "$script" | tr -d '\r' | sed -E "$normalise" > "tests/out/$name.out"
    if diff --strip-trailing-cr "tests/expected/$name.out" "tests/out/$name.out" > "tests/out/$name.diff" 2>&1
    then
        passed=$((passed + 1))
        echo "PASS $name"
    else
        failed=$((failed + 1))
        status=1
        echo "FAIL $name (diff in tests/out/$name.diff)"
    fi
done
echo "scripts: $passed passed, $failed failed"
exit $status
