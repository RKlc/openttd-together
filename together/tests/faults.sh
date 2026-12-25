#!/usr/bin/env bash
# Every check of the interface that failed in any run since, and did not end the game (assert_interface_error in src/error.cpp). After a round of tests this has to say "none".
#   faults.sh [folder ...]        looks into /opt/px/runs and the Windows installations of the tests when no folder is named
r=$(grep -rhs --include='session*.log' --include='log*' "FAULT IN THE INTERFACE" "${@:-/opt/px/runs}" $([ $# = 0 ] && echo /opt/px/pair) | sed 's/.*FAULT IN THE INTERFACE, the game goes on: //' | sort | uniq -c | sort -rn); echo "${r:-none}"
