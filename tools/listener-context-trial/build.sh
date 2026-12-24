#!/bin/bash
set -eu
trial_root=$(cd "$(dirname "$0")/../.." && pwd)
mkdir -p "$trial_root/build/listener-context-trial"
xcrun clang -fobjc-arc -Wall -Wextra -Werror -Wno-deprecated-declarations -framework Foundation -framework IOKit \
  "$trial_root/tools/listener-context-trial/main.m" -o "$trial_root/build/listener-context-trial/listener-context-trial"
