// Quaderland DS - eigenstaendiges Block-Sandbox-Spiel fuer Nintendo DS/DSi (libnds)
#include <nds.h>
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include "atlas_pack.h" // Texturen aus dem Classique-Texture-Pack (erzeugt mit tools/build_atlas.py)

#define W 32
#define H 24
#define D 32
#define DEG (3.14159265f/180.0f)
enum { AIR, GRASS, DIRT, STONE, WOOD, LEAF, PLANK, SAND, NETHER, EMBER, ENDST, RIFT, B_COUNT };
static const u8 tiles[B_COUNT][3] = {{0,0,0},{1,2,3},{3,3,3},{4,4,4},{5,6,5},{7,7,7},{8,8,8},{9,9,9},{10,10,10},{11,11,11},{12,12,12},{13,13,13}};
static const u8 hotbar[] = {DIRT, STONE, WOOD, PLANK, SAND, LEAF};
static const char *bname[] = {"Luft","Gras","Erde","Stein","Holz","Laub","Bretter","Sand","Netherfels","Glut","Endstein","Riss"};

static u8 world[3][W][H][D];
static u16 atlas[128 * 128];
static int dim = 0;

typedef struct { float x, y, z; int hp, alive, boss; } Mob;
static Mob mobs[6];
static float px, py, pz, vy, yaw, pitch;
static int hp = 10, hurtCD = 0, sel = 0, onGround = 0, tick = 0, bossSpawned = 0, won = 0;
static int state = 0; // 0 Titel, 1 Spiel, 2 Geheimmenue, 3 Sieg
static int menuSel = 0, seqIdx = 0, beepCh = -1, beepT = 0;

static u32 hash(u32 x, u32 y, u32 z) {
    u32 h = x * 374761393u + y * 668265263u + z * 2147483647u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
static int clampi(int v, int a, int b) { return v < a ? a : (v > b ? b : v); }

static void beep(int f) { if (beepCh >= 0) soundKill(beepCh); beepCh = soundPlayPSG(DutyCycle_50, f, 90, 64); beepT = 5; }

// ---------- Texturen (prozeduraler Fallback + Texture-Pack) ----------
static void tile(int t, int r, int g, int b, int var, int kind) {
    int tx = (t % 8) * 16, ty = (t / 8) * 16;
    for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) {
        int n = (int)(hash(x, y, t) % (2 * var + 1)) - var;
        int R = r, G = g, B = b;
        if (kind == 1 && y < 4) { R = 70; G = 160; B = 50; }          // Gras-Seite
        if (kind == 2 && (x % 4 == 0)) { R -= 25; G -= 20; B -= 10; } // Rinde
        if (kind == 3 && (y % 8 == 0)) { R -= 40; G -= 30; B -= 20; } // Bretter
        if (kind == 4 && ((x - 8) * (x - 8) + (y - 8) * (y - 8) < 30)) { R = 160; G = 60; B = 220; } // Riss
        if (kind == 5 && ((x == 4 || x == 11) && y > 4 && y < 8)) { R = 20; G = 0; B = 0; } // Augen
        atlas[(ty + y) * 128 + tx + x] = RGB15(clampi(R + n, 0, 255) >> 3, clampi(G + n, 0, 255) >> 3, clampi(B + n, 0, 255) >> 3) | BIT(15);
    }
}
static void makeAtlas(void) {
    tile(0, 0, 0, 0, 0, 0);
    tile(1, 70, 160, 50, 14, 0);  tile(2, 120, 85, 55, 14, 1); tile(3, 120, 85, 55, 14, 0);
    tile(4, 120, 120, 125, 18, 0); tile(5, 150, 115, 70, 12, 0); tile(6, 105, 75, 45, 12, 2);
    tile(7, 40, 125, 40, 22, 0);  tile(8, 190, 150, 90, 10, 3);  tile(9, 225, 210, 150, 10, 0);
    tile(10, 120, 40, 40, 16, 0); tile(11, 255, 150, 30, 30, 0); tile(12, 225, 225, 160, 12, 0);
    tile(13, 60, 20, 110, 20, 4); tile(14, 60, 140, 70, 12, 5);  tile(15, 40, 20, 70, 12, 5);
    memcpy(atlas, atlas_pack, sizeof(atlas)); // Pack-Texturen ueberschreiben die prozeduralen
}

// ---------- Welt ----------
static int inb(int x, int y, int z) { return x >= 0 && x < W && y >= 0 && y < H && z >= 0 && z < D; }
static int solid(int x, int y, int z) {
    if (x < 0 || x >= W || z < 0 || z >= D || y < 0) return 1;
    if (y >= H) return 0;
    u8 b = world[dim][x][y][z];
    return b != AIR && b != RIFT;
}
static int surfaceY(int d, int x, int z) {
    for (int y = 0; y < H; y++) if (world[d][x][y][z] == AIR) return y - 1;
    return H - 1;
}
static void gen(int d) {
    memset(world[d], 0, sizeof(world[d]));
    for (int x = 0; x < W; x++) for (int z = 0; z < D; z++) {
        if (d == 0) {
            int h = 9 + (int)(2.5f * sinf(x * 0.4f) + 2.5f * cosf(z * 0.35f)); if (h < 3) h = 3;
            for (int y = 0; y <= h; y++) world[0][x][y][z] = (y == h) ? (h <= 8 ? SAND : GRASS) : (y > h - 3 ? DIRT : STONE);
            int nearPath = abs(x - 16) < 4 && z >= 14 && z <= 22;
            if (h > 8 && !nearPath && x > 2 && x < W - 3 && z > 2 && z < D - 3 && hash(x, z, 7) % 40 == 0) {
                for (int y = 1; y <= 4; y++) world[0][x][h + y][z] = WOOD;
                for (int a = -2; a <= 2; a++) for (int c = -2; c <= 2; c++) for (int y = 3; y <= 5; y++)
                    if (world[0][x + a][h + y][z + c] == AIR && abs(a) + abs(c) < 4) world[0][x + a][h + y][z + c] = LEAF;
            }
        } else if (d == 1) {
            int h = 5 + (int)(1.5f * sinf(x * 0.5f) + 1.5f * cosf(z * 0.45f));
            for (int y = 0; y <= h; y++) world[1][x][y][z] = NETHER;
            if (hash(x, z, 3) % 25 == 0) world[1][x][h][z] = EMBER;
            for (int y = H - 4; y < H; y++) world[1][x][y][z] = NETHER;
        } else {
            int dx = x - 16, dz = z - 16;
            if (dx * dx + dz * dz < 14 * 14) for (int y = 0; y <= 6; y++) world[2][x][y][z] = ENDST;
        }
    }
    int sy = surfaceY(d, 16, 20);
    if (sy >= 0) { world[d][16][sy + 1][20] = RIFT; world[d][16][sy + 2][20] = RIFT; }
}
static void spawnPlayer(void) { px = 16.5f; pz = 16.5f; py = surfaceY(dim, 16, 16) + 1.0f; vy = 0; }
static void enterDim(int d) {
    dim = d; memset(mobs, 0, sizeof(mobs)); spawnPlayer();
    if (d == 2 && !bossSpawned) { bossSpawned = 1; mobs[0] = (Mob){16.f, 8.f, 8.f, 30, 1, 1}; }
}

// ---------- Physik ----------
static int blocked(float x, float y, float z) {
    for (int i = 0; i < 4; i++) {
        float cx = x + ((i & 1) ? 0.3f : -0.3f), cz = z + ((i & 2) ? 0.3f : -0.3f);
        int ix = (int)floorf(cx), iz = (int)floorf(cz);
        if (solid(ix, (int)floorf(y), iz) || solid(ix, (int)floorf(y + 0.9f), iz) || solid(ix, (int)floorf(y + 1.5f), iz)) return 1;
    }
    return 0;
}
static int raycast(int *hx, int *hy, int *hz, int *bx, int *by, int *bz) {
    float ex = px, ey = py + 1.6f, ez = pz;
    float dx = sinf(yaw * DEG) * cosf(pitch * DEG), dy = -sinf(pitch * DEG), dz = -cosf(yaw * DEG) * cosf(pitch * DEG);
    int lx = (int)floorf(ex), ly = (int)floorf(ey), lz = (int)floorf(ez);
    for (float t = 0.1f; t < 5.0f; t += 0.1f) {
        int cx = (int)floorf(ex + dx * t), cy = (int)floorf(ey + dy * t), cz = (int)floorf(ez + dz * t);
        if (inb(cx, cy, cz) && world[dim][cx][cy][cz] != AIR && world[dim][cx][cy][cz] != RIFT) { *hx = cx; *hy = cy; *hz = cz; *bx = lx; *by = ly; *bz = lz; return 1; }
        lx = cx; ly = cy; lz = cz;
    }
    return 0;
}

// ---------- Monster ----------
static int mobCount(void) { int n = 0; for (int i = 0; i < 6; i++) n += mobs[i].alive; return n; }
static void updateMobs(void) {
    int night = (tick / 1800) % 2;
    if (tick % 150 == 0 && mobCount() < 4 && (dim > 0 || night) && !(dim == 2)) {
        for (int i = 0; i < 6; i++) if (!mobs[i].alive) {
            float a = (hash(tick, i, 1) % 360) * DEG;
            int mx = clampi((int)(px + cosf(a) * 10), 1, W - 2), mz = clampi((int)(pz + sinf(a) * 10), 1, D - 2);
            int sy = surfaceY(dim, mx, mz);
            if (sy >= 0) mobs[i] = (Mob){mx + .5f, sy + 1.f, mz + .5f, 3, 1, 0};
            break;
        }
    }
    for (int i = 0; i < 6; i++) if (mobs[i].alive) {
        Mob *m = &mobs[i];
        float dx = px - m->x, dz = pz - m->z, dist = sqrtf(dx * dx + dz * dz) + 0.001f;
        float sp = m->boss ? 0.05f : 0.035f;
        if (dist > 0.8f) { m->x += dx / dist * sp; m->z += dz / dist * sp; }
        int sy = surfaceY(dim, clampi((int)m->x, 0, W - 1), clampi((int)m->z, 0, D - 1));
        m->y = (m->boss ? 4.f : 0.f) + (sy < 0 ? 7 : sy + 1);
        if (dist < 1.1f && fabsf(m->y - py) < 2.5f && hurtCD == 0) { hp -= m->boss ? 2 : 1; hurtCD = 45; beep(300); }
    }
}
static void attack(void) {
    for (int i = 0; i < 6; i++) if (mobs[i].alive) {
        float dx = mobs[i].x - px, dz = mobs[i].z - pz;
        if (dx * dx + dz * dz < 9.0f) {
            if (--mobs[i].hp <= 0) { mobs[i].alive = 0; if (mobs[i].boss) { won = 1; state = 3; } }
            beep(900); return;
        }
    }
}

// ---------- Rendering ----------
static const s8 F[6][4][3] = {
    {{0,1,1},{1,1,1},{1,1,0},{0,1,0}}, {{0,0,0},{1,0,0},{1,0,1},{0,0,1}},
    {{0,0,1},{1,0,1},{1,1,1},{0,1,1}}, {{1,0,0},{0,0,0},{0,1,0},{1,1,0}},
    {{1,0,1},{1,0,0},{1,1,0},{1,1,1}}, {{0,0,0},{0,0,1},{0,1,1},{0,1,0}}};
static const int NB[6][3] = {{0,1,0},{0,-1,0},{0,0,1},{0,0,-1},{1,0,0},{-1,0,0}};
static const int SH[6] = {31, 16, 26, 26, 21, 21};
static void quad(int f, int t, int shade) {
    int tx = (t % 8) * 16, ty = (t / 8) * 16;
    static const u8 U[4] = {0, 16, 16, 0}, V[4] = {16, 16, 0, 0};
    glColor(RGB15(shade, shade, shade));
    glBegin(GL_QUAD);
    for (int i = 0; i < 4; i++) {
        glTexCoord2t16(inttot16(tx + U[i]), inttot16(ty + V[i]));
        glVertex3v16(inttov16(F[f][i][0]), inttov16(F[f][i][1]), inttov16(F[f][i][2]));
    }
    glEnd();
}
static void render(void) {
    int night = (tick / 1800) % 2;
    if (dim == 0) glClearColor(night ? 1 : 12, night ? 2 : 20, night ? 6 : 31, 31);
    else if (dim == 1) glClearColor(14, 2, 1, 31); else glClearColor(2, 0, 4, 31);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); gluPerspective(70, 256.0 / 192.0, 0.1, 30);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glRotateXi((int)(pitch * DEGREES_IN_CIRCLE / 360));
    glRotateYi((int)(yaw * DEGREES_IN_CIRCLE / 360));
    glTranslatef32(-floattof32(px), -floattof32(py + 1.6f), -floattof32(pz));
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(1));
    glBindTexture(0, 1 /* wird in main gesetzt */);
    int cx = (int)px, cy = (int)py, cz = (int)pz, faces = 0;
    for (int x = clampi(cx - 6, 0, W - 1); x <= clampi(cx + 6, 0, W - 1); x++)
    for (int z = clampi(cz - 6, 0, D - 1); z <= clampi(cz + 6, 0, D - 1); z++)
    for (int y = clampi(cy - 6, 0, H - 1); y <= clampi(cy + 6, 0, H - 1); y++) {
        u8 b = world[dim][x][y][z]; if (b == AIR || faces > 1300) continue;
        int mask = 0;
        for (int f = 0; f < 6; f++) { int nx = x + NB[f][0], ny = y + NB[f][1], nz = z + NB[f][2];
            if (inb(nx, ny, nz) && world[dim][nx][ny][nz] == AIR) mask |= 1 << f; }
        if (!mask) continue;
        glPushMatrix(); glTranslatef32(inttof32(x), inttof32(y), inttof32(z));
        for (int f = 0; f < 6; f++) if (mask & (1 << f)) {
            int t = f == 0 ? tiles[b][0] : (f == 1 ? tiles[b][2] : tiles[b][1]);
            quad(f, t, (b == EMBER || b == RIFT) ? 31 : SH[f]); faces++;
        }
        glPopMatrix(1);
    }
    for (int i = 0; i < 6; i++) if (mobs[i].alive) {
        glPushMatrix();
        float s = mobs[i].boss ? 3.0f : 0.8f;
        glTranslatef32(floattof32(mobs[i].x - s / 2), floattof32(mobs[i].y), floattof32(mobs[i].z - s / 2));
        glScalef32(floattof32(s), floattof32(s), floattof32(s));
        for (int f = 0; f < 6; f++) quad(f, mobs[i].boss ? 15 : 14, SH[f]);
        glPopMatrix(1);
    }
    glFlush(0);
}

// ---------- HUD ----------
static void hud(void) {
    iprintf("\x1b[2J");
    if (state == 0) { iprintf("\n\n   QUADERLAND DS\n\n   Open-Source Sandbox\n\n   START = Spiel starten\n"); return; }
    if (state == 3) { iprintf("\n\n   GESCHAFFT!\n   Der Endboss ist besiegt.\n"); return; }
    if (state == 2) {
        static const char *it[] = {"Heilen", "Dimension wechseln", "Tag/Nacht", "Monster entfernen", "Zurueck"};
        iprintf("\n  -- GEHEIMMENUE --\n\n");
        for (int i = 0; i < 5; i++) iprintf(" %c %s\n", i == menuSel ? '>' : ' ', it[i]);
        return;
    }
    iprintf("Leben %d/10  Dim %d  %s\n", hp, dim, (tick / 1800) % 2 ? "Nacht" : "Tag");
    iprintf("Block: %s\n", bname[hotbar[sel]]);
    iprintf("Pad=gehen A=Sprung Y=abbauen\nB=setzen X=schlagen SEL=Block\nL/R drehen, Touch=umsehen\n");
}

int main(void) {
    videoSetMode(MODE_0_3D);
    vramSetBankA(VRAM_A_TEXTURE);
    consoleDemoInit();
    soundEnable();
    glInit(); glEnable(GL_TEXTURE_2D);
    glClearPolyID(63); glClearDepth(0x7FFF); glViewport(0, 0, 255, 191);
    makeAtlas();
    int tex; glGenTextures(1, &tex); glBindTexture(0, tex);
    glTexImage2D(0, 0, GL_RGB, TEXTURE_SIZE_128, TEXTURE_SIZE_128, 0, TEXGEN_TEXCOORD, atlas);
    for (int d = 0; d < 3; d++) gen(d);
    enterDim(0);
    static const int seq[7] = {KEY_UP, KEY_X, KEY_B, KEY_A, KEY_Y, KEY_LEFT, KEY_DOWN};
    touchPosition t, last; int touching = 0;

    while (1) {
        scanKeys();
        int down = keysDown(), held = keysHeld();
        // Geheimsequenz: Oben, X, B, A, Y, Links, Unten (nirgends im Spiel erklaert)
        int mask = KEY_UP | KEY_DOWN | KEY_LEFT | KEY_X | KEY_Y | KEY_A | KEY_B;
        if (state == 1 && (down & mask)) {
            if (down & seq[seqIdx]) seqIdx++; else seqIdx = (down & seq[0]) ? 1 : 0;
            if (seqIdx == 7) { seqIdx = 0; state = 2; menuSel = 0; }
        }
        if (state == 0) { if (down & KEY_START) state = 1; }
        else if (state == 2) {
            if (down & KEY_UP) menuSel = (menuSel + 4) % 5;
            if (down & KEY_DOWN) menuSel = (menuSel + 1) % 5;
            if (down & KEY_B) state = 1;
            if (down & KEY_A) {
                if (menuSel == 0) hp = 10;
                if (menuSel == 1) enterDim((dim + 1) % 3);
                if (menuSel == 2) tick = ((tick / 1800) + 1) * 1800;
                if (menuSel == 3) memset(mobs, 0, sizeof(mobs));
                if (menuSel == 4) state = 1;
            }
        } else if (state == 1) {
            tick++; if (hurtCD) hurtCD--;
            if (held & KEY_L) yaw -= 3;
            if (held & KEY_R) yaw += 3;
            if (held & KEY_TOUCH) { touchRead(&t);
                if (touching) { yaw += (t.px - last.px) * 0.6f; pitch += (t.py - last.py) * 0.4f; }
                last = t; touching = 1; } else touching = 0;
            if (pitch > 85) pitch = 85;
            if (pitch < -85) pitch = -85;
            float fx = sinf(yaw * DEG), fz = -cosf(yaw * DEG), rx = cosf(yaw * DEG), rz = sinf(yaw * DEG), mx = 0, mz = 0;
            if (held & KEY_UP) { mx += fx; mz += fz; } if (held & KEY_DOWN) { mx -= fx; mz -= fz; }
            if (held & KEY_RIGHT) { mx += rx; mz += rz; } if (held & KEY_LEFT) { mx -= rx; mz -= rz; }
            mx *= 0.08f; mz *= 0.08f;
            if (!blocked(px + mx, py, pz)) px += mx;
            if (!blocked(px, py, pz + mz)) pz += mz;
            vy -= 0.02f; if (vy < -0.5f) vy = -0.5f;
            if (!blocked(px, py + vy, pz)) { py += vy; onGround = 0; } else { if (vy < 0) onGround = 1; vy = 0; }
            if ((down & KEY_A) && onGround) { vy = 0.22f; }
            if (down & KEY_SELECT) sel = (sel + 1) % (int)sizeof(hotbar);
            int hx, hy, hz, bx, by, bz;
            if ((down & KEY_Y) && raycast(&hx, &hy, &hz, &bx, &by, &bz)) { world[dim][hx][hy][hz] = AIR; beep(500); }
            if ((down & KEY_B) && raycast(&hx, &hy, &hz, &bx, &by, &bz) && inb(bx, by, bz)
                && !((bx == (int)px && bz == (int)pz) && (by == (int)py || by == (int)py + 1))) { world[dim][bx][by][bz] = hotbar[sel]; beep(700); }
            if (down & KEY_X) attack();
            if (world[dim][clampi((int)px, 0, W - 1)][clampi((int)(py + 0.5f), 0, H - 1)][clampi((int)pz, 0, D - 1)] == RIFT) enterDim((dim + 1) % 3);
            updateMobs();
            if (hp <= 0 || py < -8) { hp = 10; enterDim(0); }
        }
        if (beepT && --beepT == 0 && beepCh >= 0) { soundKill(beepCh); beepCh = -1; }
        if (state != 0 && state != 3) render(); else { glClearColor(2, 3, 8, 31); glFlush(0); }
        if (tick % 10 == 0 || down) hud();
        swiWaitForVBlank();
    }
    return 0;
}
