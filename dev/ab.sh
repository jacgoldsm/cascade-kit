#!/bin/bash
# ab.sh ENGINE NET PAIRS JOBS GO opt1 opt2 ... : each option set (commas for several) against the default, JOBS matches at once
E=$1; N=$2; PR=$3; J=$4; G=$5; shift 5; D="$(dirname "$0")"
export E N PR G D
printf '%s\n' "$@" | xargs -P $J -I{} bash -c 'o="{}"; echo "$o: $(python3 $D/match.py "$E net=$N ${o//,/ }" "$E net=$N" -c 1 --pairs $PR --go "$G" | tail -1)"'
