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
compare() {
    if diff --strip-trailing-cr "tests/expected/$1.out" "tests/out/$1.out" > "tests/out/$1.diff" 2>&1
    then
        passed=$((passed + 1))
        echo "PASS $1"
    else
        failed=$((failed + 1))
        status=1
        echo "FAIL $1 (diff in tests/out/$1.diff)"
    fi
}

for script in tests/scripts/*.txt
do
    [ -e "$script" ] || continue
    name=$(basename "$script" .txt)
    ./papertrail "$script" | tr -d '\r' | sed -E "$normalise" > "tests/out/$name.out"
    compare "$name"
done

#Keyboard tests go in on standard input: prompts but no echo, and the end of input acts as exit
for input in tests/keyboard/*.txt
do
    [ -e "$input" ] || continue
    name=$(basename "$input" .txt)
    ./papertrail < "$input" | tr -d '\r' | sed -E "$normalise" > "tests/out/$name.out"
    compare "$name"
done

#Command-line edge cases: a missing script, and too many arguments
./papertrail tests/scripts/run/missing.txt | tr -d '\r' | sed -E "$normalise" > tests/out/2_missing_script.out
compare 2_missing_script
./papertrail a b | tr -d '\r' | sed -E "$normalise" > tests/out/2_two_arguments.out
compare 2_two_arguments
echo "scripts: $passed passed, $failed failed"
exit $status
