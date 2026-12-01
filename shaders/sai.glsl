// SPDX-License-Identifier: GPL-2.0-or-later
// 2xSaI, Super 2xSaI and Super Eagle by Derek Liauw Kie Fa (1999-2001).
// Classic decision trees, cross-checked against the scalar VisualBoyAdvance-M port.
uniform int uVariant;  // 0 = 2xSaI, 1 = Super Eagle, 2 = Super 2xSaI

// Neighbourhood:
//   i e f j
//   g a b k
//   h c d l
//   m n o p
struct Neighbors {
    uvec3 i, e, f, j, g, a, b, k, h, c, d, l, m, n, o, p;
};

uvec3 halfMix(uvec3 a, uvec3 b) { return (a + b) / 2u; }

uvec3 quarterMix(uvec3 a, uvec3 b, uvec3 c, uvec3 d) {
    return (a + b + c + d) / 4u;
}

uvec3 favor(uvec3 a, uvec3 b) { return quarterMix(a, a, a, b); }

int vote(uvec3 a, uvec3 b, uvec3 c, uvec3 d) {
    int matchesA = int(a == c) + int(a == d);
    int matchesB = int(a != c && b == c) + int(a != d && b == d);
    return int(matchesA <= 1) - int(matchesB <= 1);
}

int diagonalVote(Neighbors q) {
    return vote(q.b, q.a, q.h, q.n) + vote(q.b, q.a, q.g, q.e) +
           vote(q.b, q.a, q.o, q.l) + vote(q.b, q.a, q.f, q.k);
}

uvec3 sai(Neighbors q, ivec2 sub) {
    if (sub == ivec2(0)) return q.a;
    bool ad = q.a == q.d;
    bool bc = q.b == q.c;
    bool top = sub.y == 0;
    bool left = sub.x == 0;
    bool diagonal = !top && !left;

    if (ad && !bc) {
        if (diagonal) return q.a;
        if (top && ((q.a == q.e && q.b == q.l) ||
                    (q.a == q.c && q.a == q.f && q.b != q.e && q.b == q.j))) return q.a;
        if (left && ((q.a == q.g && q.c == q.o) ||
                     (q.a == q.b && q.a == q.h && q.g != q.c && q.c == q.m))) return q.a;
    } else if (bc && !ad) {
        if (diagonal) return q.b;
        if (top && ((q.b == q.f && q.a == q.h) ||
                    (q.b == q.e && q.b == q.d && q.a != q.f && q.a == q.i))) return q.b;
        if (left && ((q.c == q.h && q.a == q.f) ||
                     (q.c == q.g && q.c == q.d && q.a != q.h && q.a == q.i))) return q.c;
    } else if (ad && bc) {
        if (q.a == q.b) return q.a;
        if (diagonal) {
            int edge = vote(q.a, q.b, q.g, q.e) - vote(q.b, q.a, q.k, q.f) -
                       vote(q.b, q.a, q.h, q.n) + vote(q.a, q.b, q.l, q.o);
            if (edge != 0) return edge > 0 ? q.a : q.b;
        }
    } else {
        if (top) {
            if (q.a == q.c && q.a == q.f && q.b != q.e && q.b == q.j) return q.a;
            if (q.b == q.e && q.b == q.d && q.a != q.f && q.a == q.i) return q.b;
        }
        if (left) {
            if (q.a == q.b && q.a == q.h && q.g != q.c && q.c == q.m) return q.a;
            if (q.c == q.g && q.c == q.d && q.a != q.h && q.a == q.i) return q.c;
        }
    }

    if (top) return halfMix(q.a, q.b);
    if (left) return halfMix(q.a, q.c);
    return quarterMix(q.a, q.b, q.c, q.d);
}

uvec3 eagle(Neighbors q, ivec2 sub) {
    bool top = sub.y == 0;
    bool left = sub.x == 0;
    bool mainDiagonal = top == left;
    bool ad = q.a == q.d;
    bool bc = q.b == q.c;
    if (bc && !ad) {
        if (!mainDiagonal) return q.b;
        uvec3 other = top ? q.a : q.d;
        bool favorEdge = top ? (q.h == q.c || q.b == q.f) : (q.b == q.k || q.c == q.n);
        return favorEdge ? halfMix(q.b, halfMix(q.b, other)) : halfMix(q.b, other);
    }
    if (ad && !bc) {
        if (mainDiagonal) return q.a;
        bool favorEdge = top ? (q.e == q.a || q.d == q.l) : (q.d == q.o || q.g == q.a);
        if (favorEdge) return halfMix(q.a, halfMix(q.a, top ? q.b : q.c));
        return top ? halfMix(q.a, q.b) : halfMix(q.c, q.d);
    }
    if (ad && bc) {
        int edge = diagonalVote(q);
        if (edge > 0) return mainDiagonal ? halfMix(q.a, q.b) : q.b;
        if (edge < 0) return mainDiagonal ? q.a : halfMix(q.a, q.b);
        return mainDiagonal ? q.a : q.b;
    }
    if (mainDiagonal) return favor(top ? q.a : q.d, halfMix(q.c, q.b));
    return favor(top ? q.b : q.c, halfMix(q.a, q.d));
}

uvec3 superSai(Neighbors q, ivec2 sub) {
    bool top = sub.y == 0;
    bool ad = q.a == q.d;
    bool bc = q.b == q.c;
    if (sub.x == 0) {
        if (top) {
            bool smoothEdge = (bc && !ad && q.h == q.c && q.c != q.f) ||
                          (q.g == q.c && q.d == q.c && q.h != q.a && q.c != q.i);
            return smoothEdge ? halfMix(q.a, q.c) : q.a;
        }
        bool smoothEdge = (ad && !bc && q.g == q.a && q.a != q.o) ||
                      (q.a == q.h && q.b == q.a && q.g != q.c && q.a != q.m);
        return smoothEdge ? halfMix(q.a, q.c) : q.c;
    }

    if (bc && !ad) return q.c;
    if (ad && !bc) return q.a;
    if (ad && bc) {
        int edge = diagonalVote(q);
        if (edge != 0) return edge > 0 ? q.b : q.a;
        return halfMix(q.a, q.b);
    }
    if (top) {
        if (q.b == q.d && q.b == q.e && q.a != q.f && q.b != q.i) return favor(q.b, q.a);
        if (q.a == q.c && q.a == q.f && q.e != q.b && q.a != q.j) return favor(q.a, q.b);
        return halfMix(q.a, q.b);
    }
    if (q.b == q.d && q.d == q.n && q.c != q.o && q.d != q.m) return favor(q.d, q.c);
    if (q.a == q.c && q.c == q.o && q.n != q.d && q.c != q.p) return favor(q.c, q.d);
    return halfMix(q.c, q.d);
}

uvec3 colorAt(ivec2 p, int x, int y) {
    return uvec3(round(pixel(p + ivec2(x, y)) * 255.0));
}

void main() {
    ivec2 o = ivec2(gl_FragCoord.xy);
    ivec2 p = o / 2;
    ivec2 sub = o % 2;
    Neighbors q = Neighbors(
        colorAt(p, -1, -1), colorAt(p, 0, -1), colorAt(p, 1, -1), colorAt(p, 2, -1),
        colorAt(p, -1,  0), colorAt(p, 0,  0), colorAt(p, 1,  0), colorAt(p, 2,  0),
        colorAt(p, -1,  1), colorAt(p, 0,  1), colorAt(p, 1,  1), colorAt(p, 2,  1),
        colorAt(p, -1,  2), colorAt(p, 0,  2), colorAt(p, 1,  2), colorAt(p, 2,  2));
    uvec3 color = q.a;
    if (uVariant == 0) color = sai(q, sub);
    if (uVariant == 1) color = eagle(q, sub);
    if (uVariant == 2) color = superSai(q, sub);
    fragColor = vec4(vec3(color) / 255.0, 1.0);
}
