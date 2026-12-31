#!/bin/zsh
set -eu
cd "${0:A:h}"
exec /usr/bin/env python3 -B Tools/Rylra/host_camp.py start --play "$@"
