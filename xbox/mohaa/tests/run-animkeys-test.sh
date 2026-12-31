#!/bin/sh
# Animation key frames (skeletor_xbox_keys.h), on the PC
set -e
cd "$(dirname "$0")"
c++ -O2 -Wall -o /tmp/test_animkeys test_animkeys.cpp -lm
/tmp/test_animkeys
