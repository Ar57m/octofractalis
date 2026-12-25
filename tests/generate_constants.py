#!/usr/bin/env python3
"""Reproduce fixed elementary constants; development only."""
import mpmath as mp
mp.mp.dps=240
for name,value in (("pi",mp.pi),("ln2",mp.log(2))):
    print(f'{name}: "{value}"')
