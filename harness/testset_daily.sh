#!/bin/bash
# Records the test set every day at 00:05 on msm2b (run in tmux session harness-rec). A run that dies (earlyoom, a
# boot timeout) is continued by starting record_testset.py again, up to 5 starts.
cd "$(dirname "$0")/.."
while true; do
  sleep $(( $(date -d "tomorrow 00:05" +%s) - $(date +%s) ))
  for i in 1 2 3 4 5; do
    MSM2_INSTANCE=msm2b python3 -u harness/record_testset.py >> data/scratch/harness/testset.log 2>&1 && break
    sleep 60
  done
done
