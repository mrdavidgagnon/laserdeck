#!/bin/bash
# Pretends to be four Ether Dreams on this computer, so you can try arming,
# zones and line-up with no lasers connected. Close this window to stop.
cd "$(dirname "$0")"
echo "Leave this window open. In LaserDeck, click Assign controllers."
exec python3 tests/fake_etherdream.py -
