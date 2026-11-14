#!/bin/sh
cd "$(dirname "$0")" || exit 1
mkdir -p results

make clean
if ! make > results/build.txt 2>&1; then
    cat results/build.txt
    echo "BUILD FAILED"
    exit 1
fi
cat results/build.txt

{
    uname -srm
    grep PRETTY_NAME /etc/os-release
    gcc --version | head -1
    echo "cores: $(nproc)"
    echo "user: $(id -un) (uid $(id -u))"
    date
} > results/machine.txt
cat results/machine.txt

failed=0
for prog in test_basic test_preempt test_edge test_blocking test_race bench; do
    echo
    echo "===== $prog ====="
    ./$prog > results/$prog.txt 2>&1
    code=$?
    cat results/$prog.txt
    if [ $code -ne 0 ]; then
        echo "$prog exited with code $code"
        failed=1
    fi
done

echo
if [ $failed -eq 0 ]; then
    echo "ALL PROGRAMS PASSED, outputs saved in results/"
else
    echo "SOMETHING FAILED, see results/"
fi
exit $failed
