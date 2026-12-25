#!/usr/bin/env python3
"""Generate range-scaled Stirling and Euler–Maclaurin coefficients (test/build-time only)."""
from pathlib import Path
import mpmath as mp
mp.mp.dps=250
out=['#pragma once','#include <array>','#include <string_view>','namespace fixed_special {']
def emit(name,values):
    out.append(f'inline constexpr std::array<std::string_view,{len(values)}> {name}{{{{')
    out.extend('    "'+mp.nstr(v,218)+'",' for v in values)
    out.append('}};')
for n,k in [(32,24),(64,48),(128,96)]:
    emit(f'stirling{n}',[mp.bernoulli(2*j)/(2*j*(2*j-1)*mp.mpf(n)**(2*j-1)) for j in range(1,k+1)])
emit('eulerMaclaurin',[mp.bernoulli(2*j)/mp.factorial(2*j) for j in range(1,97)])
out.append('}')
(Path(__file__).resolve().parents[1]/'src/core/fixed_special_constants.h').write_text('\n'.join(out)+'\n')
