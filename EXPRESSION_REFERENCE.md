# Expression reference

An expression produces the next value of z. There is no assignment, statement language or variable declaration. For example:

    z*z+c
    sin(z)/(mag(z)+0.5)+c
    conj(z)^2+c
    if(it<5,z*z+c,sin(z)+c)

## Number systems

2D complex: 1, i
4D quaternion: 1, i, j, k
8D octonion: 1, i, j, k, l, m, n, o

Use 0.3+2i-0.1j (where j is available). Multiplication order matters in 4D and 8D. Octonion multiplication is also non-associative: (a*b)*c and a*(b*c) need not agree.

Decimal and scientific notation are accepted (1.5, 1e-12, 2.5i). Fixed literals are parsed directly at the selected precision, not converted through double. Intermediate values remain in the chosen number system.

## Variables

z — current orbit value.
c — parameter (pixel coordinate in Mandelbrot mode; constant in Julia mode).
it — zero-based iteration index.
x, y — pixel indices for escape-time; orbit coordinates for Flame; initial sample coordinates for Buddhabrot.
pi, e, phi — mathematical constants.
array[0] — currently zero in the renderer; no user array editor is implemented.

In Julia mode the first two initial z components come from the coordinate; in Mandelbrot mode those components of c come from the coordinate. Remaining components come from the state. Screen y increases downward, as in the original renderer, and the coordinate tooltip reports the actual imaginary coordinate.

## Operators

From lowest to highest precedence:
- condition ? trueValue : falseValue (lazy, right-associative)
- || : short-circuit OR
- && : short-circuit AND
- +, - : addition and subtraction
- <, >, <=, >= : compare magnitudes
- =, ==, != : exact component equality or inequality
- & : cosine similarity (zero vector returns zero)
- *, /, % : multiply, divide, componentwise floor-modulo (zero divisor convention: 0 for that component)
- ^ : power, right-associative
- unary +, -, ! (logical NOT), and parentheses

Use parentheses freely. Unlike standard arithmetic notation, unary minus is applied before power, and comparisons bind more tightly than addition. For example, (1+2)>2 and -(2^2) are unambiguous.

Divide a by b means a*inverse(b); inverse(b)=conj(b)/mag(b)^2. Right division is not a general-purpose equation solver in non-associative algebras.

## Functions

Elementary:
sqrt(z), exp(z), log(z) (natural logarithm), logn(z,b), pow(z,b), root(z,b)
sin(z), cos(z), tan(z), sinh(z), cosh(z), tanh(z)

Component and magnitude:
conj(z), mag(z), abs(z) (componentwise absolute value), arg(z) (radians)
re(z) (real component), im(z) (imaginary vector)
i(z), j(z), k(z), l(z), m(z), n(z), o(z) (scalar component; dimension dependent)
round(z), sign(z) (componentwise)
min(a,b), max(a,b) (choose by magnitude)
dot(a,b) (componentwise product, not scalar dot product)

Interpolation and rotation:
mix(a,b,t) — a+(b-a)*re(t)
componentmix(a,b,t) — interpolate separately by each component of t
lerp(a,b,t) — Hypercomplex interpolation; uses mag(t), flips b when scalar dot(a,b)<0
spin(z,angle,axis) — plane rotation in radians; floor(mag(axis)) selects pairs from the ordered 8D list (real,i), (real,j), ... (n,o); pairs outside the active dimension do nothing
rotation(z,angle,axis) — planar complex rotation, or sandwich rotation by the normalized imaginary part of axis for quaternions/octonions

Condition and random:
if(condition,a,b) — chooses a when re(condition) is nonzero, otherwise b. Both arguments are evaluated eagerly for compatibility.
condition ? a : b — evaluates only the selected branch. For example, mag(z)>0?1/z:0. Logical operators &&, || and ! use the same real-component truth rule and return real 0 or 1. && and || skip the right operand if its value cannot change the result. The single & remains cosine similarity.

rand(a,b,seed) — componentwise random interpolation between bounds using SplitMix64. A nonzero integer seed repeats the same value for the same bounds and precision. A zero seed advances an independent per-orbit stream derived from the render seed (in the calculator, a session-local random stream). Seed conversion uses the low 32 bits of the absolute integer part of the real component. Results may differ across precision modes and from v0.8.0. Density sampling is unchanged. The IFS final transform has its own expression stream.

Geometry (all return a nonnegative real value, using Euclidean component geometry in the active 2/4/8 dimensions):
- distance(a,b): distance between points.
- line(a,b,q): distance from q to the infinite line through a,b. If a=b, distance to that point.
- segment(a,b,q): distance to the finite closed segment.
- circle(center,radius,q): unsigned distance to the circle/sphere/hypersphere surface. Radius is a nonnegative real scalar.
- rect(a,b,q): unsigned distance to the boundary of the axis-aligned box with opposite corners a,b (works with reversed corners and degenerate boxes).
- triangle(a,b,c,q): distance to the three closed edges, not the filled triangle.
- ellipsoid(center,radii,q): each component of radii must be strictly positive. Returns the continuous conservative surface-distance bound abs(norm((q-center)*min(radii)/radii)-min(radii)), with componentwise scaling. It is zero on the ellipsoid, exact for equal radii, and generally a lower bound rather than exact nearest-surface distance.

Examples:
    line(-1,1,z)
    segment(-1-i,1+i,z)
    circle(0,0.5,z)
    rect(-1-i,1+i,z)
    triangle(-1,1,i,z)
    ellipsoid(0,2+i,z)
    z*z+c+0.1i*circle(0,0.5,z)

For 4D/8D ellipsoids specify all semiaxes, e.g. 2+1i+1j+1k. Geometry functions return distances; they do not automatically track the minimum distance over an entire orbit. Dedicated orbit-trap coloring is future work.

Special:
gamma(z) — Gamma function, poles at nonpositive integers
zeta(z) — Riemann zeta function, pole at 1
airy(z) — Airy Ai function
These use numerical approximations. Native and fixed approximations need not agree to every bit, especially at large imaginary arguments, near poles, or outside their convergence/range. 

## Rendering

Escape-time uses the first expression. Invalid arithmetic is marked magenta. A valid orbit escapes when its norm reaches the specified radius. Fast mode may stop a stationary orbit early; disable it for equations that depend on it or random state.

Flame cycles through nonempty expressions and splats weighted light along a feedback-driven orbit. It is an experimental light renderer, not the standard affine IFS flame algorithm.

Buddhabrot uses the first expression and plots only the valid prefix of escaping orbits. Canonical sampling covers a fixed region; viewport sampling restricts starting samples to the visible rectangle, which can be useful for deep zooms. Undefined orbits are discarded.

FP32 and FP64 use native floating-point arithmetic. Fixed 128/256/512 means fractional bits plus 64 integer bits; it does not mean arbitrary exponent range. Guard bits help elementary operations, but special functions and density lighting are approximate. Fixed density projection subtracts the exact camera origin before converting to screen coordinates.

IFS uses a weighted chaos game with up to four arbitrary transformations, a plot-only final transform and density rendering. Flame coloring is always enabled (structural, orbit or hybrid RGB). Ordinary IFS samples initial z while holding c fixed. Flame dynamics samples c with fixed initial z. Ordinary IFS uses [-1,1]² for world seeds; Flame dynamics uses [-2.5,1.5] × [-2,2]. Both respect viewport/world/adaptive domain selection. Structural coloring follows transformation identity and approaches a single color with just one equation; choose Orbit or Hybrid for orbit-dependent color. All dimensions support viewport, world, and importance-weighted adaptive world seed domains in native FP32/64. Native Buddhabrot also supports adaptive world sampling. Light Flame supports viewport (original behavior) or fixed world sampling.

There is a 384-character expression buffer (383 usable characters) and a 16-register bytecode limit. Invalid expressions produce a render error; use a simpler expression if the register limit is exceeded.
