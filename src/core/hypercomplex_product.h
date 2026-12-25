#pragma once
#include "math_wrapper.h"

template<int Dim,class S>
HOST_DEVICE inline void hypercomplexProduct(S (&res)[Dim],const S (&a)[Dim],const S (&b)[Dim]) {
        if constexpr (Dim == 2) {
            res[0] = a[0] * b[0] - a[1] * b[1];
            res[1] = a[0] * b[1] + a[1] * b[0];
        }
        else if constexpr (Dim == 4) {
            const S r = a[0], i = a[1], j = a[2], k = a[3];
            const S or_ = b[0], oi = b[1], oj = b[2], ok = b[3];
            res[0] = r * or_ - i * oi - j * oj - k * ok;
            res[1] = r * oi + i * or_ + j * ok - k * oj;
            res[2] = r * oj - i * ok + j * or_ + k * oi;
            res[3] = r * ok + i * oj - j * oi + k * or_;
        }
        else if constexpr (Dim == 8) {
            // Cayley-Dickson: (A,B)(C,D) = (AC - conj(D)B, DA + B conj(C))
            const S ar = a[0], ai = a[1], aj = a[2], ak = a[3];
            const S br = a[4], bi = a[5], bj = a[6], bk = a[7];
            const S cr = b[0], ci = b[1], cj = b[2], ck = b[3];
            const S dr = b[4], di = b[5], dj = b[6], dk = b[7];

            // AC (quaternion multiplication)
            const S acr = ar * cr - ai * ci - aj * cj - ak * ck;
            const S aci = ar * ci + ai * cr + aj * ck - ak * cj;
            const S acj = ar * cj - ai * ck + aj * cr + ak * ci;
            const S ack = ar * ck + ai * cj - aj * ci + ak * cr;

            // conj(D) B
            const S dbr = dr * br + di * bi + dj * bj + dk * bk;
            const S dbi = dr * bi - di * br - dj * bk + dk * bj;
            const S dbj = dr * bj + di * bk - dj * br - dk * bi;
            const S dbk = dr * bk - di * bj + dj * bi - dk * br;

            // first half = AC - conj(D)B
            res[0] = acr - dbr;
            res[1] = aci - dbi;
            res[2] = acj - dbj;
            res[3] = ack - dbk;

            // D A
            const S dar = dr * ar - di * ai - dj * aj - dk * ak;
            const S dai = dr * ai + di * ar + dj * ak - dk * aj;
            const S daj = dr * aj - di * ak + dj * ar + dk * ai;
            const S dak = dr * ak + di * aj - dj * ai + dk * ar;

            // B conj(C)
            const S bcr = br * cr + bi * ci + bj * cj + bk * ck;
            const S bci = -br * ci + bi * cr - bj * ck + bk * cj;
            const S bcj = -br * cj + bi * ck + bj * cr - bk * ci;
            const S bck = -br * ck - bi * cj + bj * ci + bk * cr;

            // second half = D A + B conj(C)
            res[4] = dar + bcr;
            res[5] = dai + bci;
            res[6] = daj + bcj;
            res[7] = dak + bck;
        }

}
