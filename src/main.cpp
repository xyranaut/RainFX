// RainFX: rain you can see, for SA 1.0 (US), an ASI plugin.
//
//  - Puddles. As it rains the roads and pavements get wet and puddles form
//    where you look, more and bigger the harder and longer it rains, a few
//    at a time. They show the sky faintly (wet ground darkens, a puddle
//    gives back a little of the light above it, never a mirror), with rings
//    where the rain falls in them. After the rain they shrink and dry over a
//    few minutes. At night the game's own reflections of lights on wet roads
//    still play over them.
//  - Drops on the screen, when the rain reaches the camera: small and clear,
//    a thin rim and a glint, not bubbles. How many depends on you, not on the
//    camera: on foot some, on a bike or in an open-top car more, in a closed
//    car or under a roof none; more the faster you go, and they run down and
//    aside with your own movement. Turning the camera leaves them be: no
//    streaks.
//  - Blood on the screen, when someone is shot or cut close to the camera:
//    dark red drops, more the closer it is, that run down slowly and fade.
//    Their own switch ([Blood]), apart from the rain's.
//
// Inspired by Rain Mods by TrushinVlad (updated by ArtemQa146); its own code.
//
// How: the game's call to CCoronas::RenderReflections (in RenderScene, just
// after the roads) is taken to draw the puddles first; its call to
// CHud::Draw (in Render2dStuff) to draw the drops under the HUD; the call in
// Fx_c::AddBlood that adds each blood particle, to see where blood is (as
// RainFX loads, and again on the first frame in a game: InstallBlood). Each
// goes on to what was there before (the game's, or another plugin's).

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

// ---- the game (1.0 US)

struct V3 {
  float x, y, z;
};
V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 Cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
V3 Normalised(V3 a) {
  const float l = std::sqrt(Dot(a, a));
  return l > 1e-6f ? a * (1.0f / l) : V3{0, 0, 1};
}

auto& g_rain = *reinterpret_cast<float*>(0x00C81324);        // CWeather::Rain, 0..1
auto& g_underwater = *reinterpret_cast<float*>(0x00C8132C);  // CWeather::UnderWaterness
auto& g_area = *reinterpret_cast<int32_t*>(0x00B72914);      // CGame::currArea: 0 outside
auto& g_time_ms = *reinterpret_cast<uint32_t*>(0x00B7CB84);  // CTimer::m_snTimeInMilliseconds
auto& g_code_pause = *reinterpret_cast<uint8_t*>(0x00B7CB48);
auto& g_user_pause = *reinterpret_cast<uint8_t*>(0x00B7CB49);
auto& g_cutscene = *reinterpret_cast<uint8_t*>(0x00B5F851);  // CCutsceneMgr::ms_running
auto& g_player = *reinterpret_cast<uint8_t**>(0x00B7CD98);   // CWorld::Players[0].m_pPed
auto& g_camera_matrix = *reinterpret_cast<float**>(0x00B6F03C);
auto& g_screen_w = *reinterpret_cast<int32_t*>(0x00C17044);  // RsGlobal.maximumWidth
auto& g_screen_h = *reinterpret_cast<int32_t*>(0x00C17048);
auto& g_rw_engine = *reinterpret_cast<uint8_t**>(0x00C97B24);  // RwEngineInstance
// CTimeCycle::m_CurrentColours: the sky's top and bottom colours (unsigned
// shorts) at +0x24 and +0x2A.
const uint8_t* const g_colours = reinterpret_cast<const uint8_t*>(0x00B7C4A0);

const auto CamNoRain = reinterpret_cast<bool(__cdecl*)()>(0x0072DDB0);     // CCullZones
const auto PlayerNoRain = reinterpret_cast<bool(__cdecl*)()>(0x0072DDC0);  // CCullZones

struct ColPoint {
  V3 point;
  float pad0;
  V3 normal;
  float pad1;
  uint8_t surface_a, piece_a, light_a, pad2, surface_b, piece_b, light_b, pad3;
  float depth;
};
// CWorld::ProcessVerticalLine(origin, end z, colpoint, entity, buildings,
// vehicles, peds, objects, dummies, see-through check, stored poly).
const auto ProcessVerticalLine = reinterpret_cast<bool(__cdecl*)(const V3&, float, ColPoint&, void*&, bool, bool,
                                                                 bool, bool, bool, bool, void*)>(0x005674E0);
// CWorld::GetIsLineOfSightClear(from, to, buildings, vehicles, peds,
// objects, dummies, see-through check, camera-ignore check).
const auto LineOfSightClear =
    reinterpret_cast<bool(__cdecl*)(const V3&, const V3&, bool, bool, bool, bool, bool, bool, bool)>(0x0056A490);

// RenderWare.
struct RwRaster;
const auto RasterCreate = reinterpret_cast<RwRaster*(__cdecl*)(int, int, int, int)>(0x007FB230);
const auto RasterLock = reinterpret_cast<uint8_t*(__cdecl*)(RwRaster*, uint8_t, int)>(0x007FB2D0);
const auto RasterUnlock = reinterpret_cast<RwRaster*(__cdecl*)(RwRaster*)>(0x007FAEC0);
const auto Im3DTransform = reinterpret_cast<void*(__cdecl*)(void*, uint32_t, void*, uint32_t)>(0x007EF450);
const auto Im3DRenderIndexed = reinterpret_cast<int(__cdecl*)(int, uint16_t*, int)>(0x007EF550);
const auto Im3DEnd = reinterpret_cast<int(__cdecl*)()>(0x007EF520);

// The open device's functions (RwGlobals.dOpenDevice, at +0x10).
using StateFn = int(__cdecl*)(int, void*);
using Im2DIndexedFn = int(__cdecl*)(int, void*, int, uint16_t*, int);
StateFn StateSet() { return *reinterpret_cast<StateFn*>(g_rw_engine + 0x20); }
StateFn StateGet() { return *reinterpret_cast<StateFn*>(g_rw_engine + 0x24); }
Im2DIndexedFn Im2DIndexed() { return *reinterpret_cast<Im2DIndexedFn*>(g_rw_engine + 0x34); }
float NearScreenZ() { return *reinterpret_cast<float*>(g_rw_engine + 0x18); }

enum : int {
  kTextureRaster = 1, kTextureAddress = 2, kZTest = 6, kZWrite = 8, kTextureFilter = 9, kSrcBlend = 10,
  kDestBlend = 11, kVertexAlpha = 12, kFog = 14, kCull = 20, kAlphaTestFunction = 29, kAlphaTestRef = 30,
};
enum : int { kBlendOne = 2, kBlendSrcAlpha = 5, kBlendInvSrcAlpha = 6, kFilterLinear = 2, kAddressClamp = 3 };
constexpr int kTriList = 3;
constexpr uint32_t kIm3DFlags = 1 | 8 | 16;  // rwIM3D_VERTEXUV | VERTEXXYZ | VERTEXRGBA

struct Im3DVertex {  // RxObjSpace3DVertex (D3D9)
  V3 pos, normal;
  uint32_t colour;  // ARGB
  float u, v;
};
struct Im2DVertex {  // RwD3D9Vertex
  float x, y, z, rhw;
  uint32_t colour;
  float u, v;
};

// The render states RainFX changes, put back as they were.
struct SavedStates {
  static constexpr int kStates[] = {kTextureRaster, kTextureAddress, kZTest,  kZWrite, kTextureFilter,
                                    kSrcBlend,      kDestBlend,      kVertexAlpha, kFog, kCull,
                                    kAlphaTestFunction, kAlphaTestRef};
  uintptr_t values[sizeof kStates / sizeof kStates[0]] = {};
  SavedStates() {
    for (size_t i = 0; i < sizeof kStates / sizeof kStates[0]; i++) StateGet()(kStates[i], &values[i]);
  }
  ~SavedStates() {
    for (size_t i = 0; i < sizeof kStates / sizeof kStates[0]; i++)
      StateSet()(kStates[i], reinterpret_cast<void*>(values[i]));
  }
};
void Set(int state, uintptr_t value) { StateSet()(state, reinterpret_cast<void*>(value)); }

// ---- settings (RainFX.ini, next to the plugin)

struct Settings {
  bool puddles = true, ripples = true, drops = true, blood = true;
  int puddle_count = 60;
  float reflection = 0.6f;  // how much of the sky a puddle shows, 0..1
  float darken = 0.35f;     // how much darker the ground under one is, 0..1
  float drop_amount = 1.0f, drop_size = 1.0f;
  float force_rain = 0.0f;  // a rain strength to try RainFX in any weather
} g_set;

float IniFloat(const char* path, const char* section, const char* key, float def) {
  char buf[64];
  GetPrivateProfileStringA(section, key, "", buf, sizeof buf, path);
  return buf[0] ? float(std::atof(buf)) : def;
}

void ReadSettings(HMODULE module) {
  char path[MAX_PATH];
  const DWORD n = GetModuleFileNameA(module, path, MAX_PATH);
  if (!n || n >= MAX_PATH) return;
  char* dot = std::strrchr(path, '.');
  if (!dot || dot + 5 > path + MAX_PATH) return;
  std::memcpy(dot, ".ini", 5);
  g_set.puddles = GetPrivateProfileIntA("Puddles", "Enabled", 1, path) != 0;
  g_set.ripples = GetPrivateProfileIntA("Puddles", "Ripples", 1, path) != 0;
  g_set.puddle_count = std::clamp(int(GetPrivateProfileIntA("Puddles", "Count", 60, path)), 0, 120);
  g_set.darken = std::clamp(IniFloat(path, "Puddles", "Darken", 0.35f), 0.0f, 1.0f);
  g_set.reflection = std::clamp(IniFloat(path, "Puddles", "Reflection", 0.6f), 0.0f, 1.0f);
  g_set.drops = GetPrivateProfileIntA("Drops", "Enabled", 1, path) != 0;
  g_set.drop_amount = std::clamp(IniFloat(path, "Drops", "Amount", 1.0f), 0.0f, 4.0f);
  g_set.drop_size = std::clamp(IniFloat(path, "Drops", "Size", 1.0f), 0.25f, 3.0f);
  g_set.blood = GetPrivateProfileIntA("Blood", "Enabled", 1, path) != 0;
  g_set.force_rain = std::clamp(IniFloat(path, "Test", "ForceRain", 0.0f), 0.0f, 1.0f);
}

// ---- small helpers

uint32_t g_seed = 0x9E3779B9u;
float Random() {  // 0..1
  g_seed ^= g_seed << 13;
  g_seed ^= g_seed >> 17;
  g_seed ^= g_seed << 5;
  return float(g_seed & 0xFFFFFF) / float(0x1000000);
}
float Between(float lo, float hi) { return lo + (hi - lo) * Random(); }
float Smooth(float e0, float e1, float x) {
  const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
  return t * t * (3 - 2 * t);
}
uint32_t Argb(float a, float r, float g, float b) {
  auto c = [](float v) { return uint32_t(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
  return c(a) << 24 | c(r) << 16 | c(g) << 8 | c(b);
}

// A texture of `w`×`h` from a function giving each pixel's (r, g, b, a),
// 0..1, at (u, v) in -1..1.
template <typename F>
RwRaster* MakeRaster(int w, int h, F pixel) {
  RwRaster* r = RasterCreate(w, h, 32, 0x04 | 0x0500);  // rwRASTERTYPETEXTURE | rwRASTERFORMAT8888
  if (!r) return nullptr;
  uint8_t* p = RasterLock(r, 0, 0x01);  // rwRASTERLOCKWRITE
  if (!p) return nullptr;
  int stride = *reinterpret_cast<int32_t*>(reinterpret_cast<uint8_t*>(r) + 0x18);
  if (stride < w * 4) stride = w * 4;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      float c[4];
      pixel(2.0f * (x + 0.5f) / w - 1.0f, 2.0f * (y + 0.5f) / h - 1.0f, c);
      uint8_t* o = p + y * stride + x * 4;  // B, G, R, A
      for (int k = 0; k < 4; k++) o[k == 3 ? 3 : 2 - k] = uint8_t(std::clamp(c[k], 0.0f, 1.0f) * 255.0f + 0.5f);
    }
  RasterUnlock(r);
  return r;
}

// A drop: clear, a thin darker rim (the light bent at its edge), a lighter
// crescent low on the far side and a small glint high on the near one.
void DropPixel(float u, float v, float* c) {
  const float r = std::sqrt(u * u + v * v);
  float a = 0, cr = 0, cg = 0, cb = 0;
  auto over = [&](float la, float lr, float lg, float lb) {  // layer over what's there
    const float na = la + a * (1 - la);
    if (na <= 0) return;
    cr = (lr * la + cr * a * (1 - la)) / na;
    cg = (lg * la + cg * a * (1 - la)) / na;
    cb = (lb * la + cb * a * (1 - la)) / na;
    a = na;
  };
  if (r < 1.0f) {
    over(0.06f * (1 - r), 0.85f, 0.9f, 0.95f);                            // the body, barely there
    over(0.42f * Smooth(0.72f, 0.93f, r) * (1 - Smooth(0.93f, 1.0f, r)), 0.18f, 0.2f, 0.24f);  // the rim
    const float side = std::max(0.0f, (u + v) * 0.7071f);                // towards the lower right
    over(0.35f * side * Smooth(0.6f, 0.85f, r) * (1 - Smooth(0.85f, 0.98f, r)), 1, 1, 1);
    const float gu = u + 0.38f, gv = v + 0.38f, gr = std::sqrt(gu * gu + gv * gv);
    over(0.8f * (1 - Smooth(0.05f, 0.2f, gr)), 1, 1, 1);                 // the glint
  }
  c[0] = cr, c[1] = cg, c[2] = cb, c[3] = a;
}

// A drop of blood: dark red, thick in the middle, a soft edge and a small
// wet glint high on the near side.
void BloodPixel(float u, float v, float* c) {
  const float r = std::sqrt(u * u + v * v);
  c[0] = 0.42f, c[1] = 0.02f, c[2] = 0.02f, c[3] = 0;
  if (r >= 1.0f) return;
  c[3] = 0.9f * (1 - Smooth(0.7f, 1.0f, r));
  const float darker = Smooth(0.3f, 0.95f, r);  // the edge darker, as blood thins there
  c[0] = 0.42f - 0.16f * darker;
  const float gu = u + 0.35f, gv = v + 0.35f, gr = std::sqrt(gu * gu + gv * gv);
  const float glint = 0.55f * (1 - Smooth(0.04f, 0.18f, gr));
  c[0] += glint * (1 - c[0]), c[1] += glint * 0.6f, c[2] += glint * 0.6f;
}

// A puddle's outline, one of four in a 2×2 atlas: a soft-edged blob whose
// radius wanders with the angle.
void PuddlePixel(float u, float v, float* c) {
  const int cell = (u < 0 ? 0 : 1) + (v < 0 ? 0 : 2);
  const float lu = (u < 0 ? u + 0.5f : u - 0.5f) * 2, lv = (v < 0 ? v + 0.5f : v - 0.5f) * 2;  // -1..1 in the cell
  static const float kWaves[4][6] = {{0.16f, 1.3f, 0.09f, 4.1f, 0.05f, 2.2f},
                                     {0.12f, 0.4f, 0.12f, 2.9f, 0.06f, 5.0f},
                                     {0.2f, 2.0f, 0.07f, 0.7f, 0.05f, 3.6f},
                                     {0.1f, 5.1f, 0.1f, 1.9f, 0.07f, 0.3f}};
  const float* w = kWaves[cell];
  const float ang = std::atan2(lv, lu);
  const float edge = 0.78f * (1 + w[0] * std::sin(2 * ang + w[1]) + w[2] * std::sin(3 * ang + w[3]) +
                              w[4] * std::sin(5 * ang + w[5]));
  const float r = std::sqrt(lu * lu + lv * lv);
  c[0] = c[1] = c[2] = 1;
  c[3] = 1 - Smooth(edge * 0.86f, edge, r);
}

// A ring a raindrop makes on water.
void RingPixel(float u, float v, float* c) {
  const float r = std::sqrt(u * u + v * v);
  c[0] = c[1] = c[2] = 1;
  c[3] = std::max(0.0f, 1 - std::fabs(r - 0.82f) / 0.12f);
  c[3] *= c[3];
}

// ---- state

struct Puddle {
  V3 pos, normal;
  float radius, angle, alpha, grow, age;
  int cell;
};
struct Ring {
  V3 pos, normal;
  float size, age, life;
};
struct Drop {
  float x, y;  // screen, 0..1
  float size;  // pixels
  float age, life, slide_after, vx, vy;
  bool blood;
};

RwRaster* g_drop_raster = nullptr;
RwRaster* g_blood_raster = nullptr;
RwRaster* g_puddle_raster = nullptr;
RwRaster* g_ring_raster = nullptr;
bool g_textures_tried = false;

std::vector<Puddle> g_puddles;
std::vector<Ring> g_rings;
std::vector<Drop> g_drops;
float g_wetness = 0;  // 0 dry .. 1 soaked
uint32_t g_last_ms = 0;
float g_spawn_puddle = 0, g_spawn_ring = 0, g_spawn_drop = 0, g_cover_check = 0;
bool g_covered = false;

void MakeTextures() {
  if (g_textures_tried) return;
  g_textures_tried = true;
  g_drop_raster = MakeRaster(64, 64, DropPixel);
  g_blood_raster = MakeRaster(64, 64, BloodPixel);
  g_puddle_raster = MakeRaster(256, 256, PuddlePixel);
  g_ring_raster = MakeRaster(64, 64, RingPixel);
}

V3 CameraPos() {
  const float* m = g_camera_matrix;
  return m ? V3{m[12], m[13], m[14]} : V3{0, 0, 0};
}
V3 CameraForward() {
  const float* m = g_camera_matrix;
  return m ? V3{m[4], m[5], m[6]} : V3{0, 1, 0};
}
V3 CameraRight() {
  const float* m = g_camera_matrix;
  return m ? V3{m[0], m[1], m[2]} : V3{1, 0, 0};
}

float RainNow() { return std::max(g_rain, g_set.force_rain); }

// Cars without a roof: BF Injection, Hotknife, Baggage, Dozer, Forklift,
// Tractor, Feltzer, Vortex, Windsor, Bandito, Kart, Mower, Sweeper, Tug.
bool NoRoof(int16_t model) {
  switch (model) {
    case 424: case 434: case 485: case 486: case 530: case 531: case 533:
    case 539: case 555: case 568: case 571: case 572: case 574: case 583:
      return true;
    default:
      return false;
  }
}

// The player's speed (metres a second) and how much the rain reaches him:
// on foot 1, a bike or quad more, a boat a little more, an open-top car
// more, a closed one or an aircraft none (CVehicle::IsOpenTopCar).
void PlayerExposure(V3* velocity, float* exposure) {
  *velocity = {0, 0, 0};
  *exposure = 1.0f;
  const uint8_t* ped = g_player;
  if (!ped) return;
  const uint8_t* veh = *reinterpret_cast<uint8_t* const*>(ped + 0x58C);  // m_pVehicle
  const bool in_vehicle = veh && (ped[0x46D] & 1);                       // bInVehicle
  const uint8_t* body = in_vehicle ? veh : ped;
  const V3 speed = *reinterpret_cast<const V3*>(body + 0x44);  // m_vecMoveSpeed, per 1/50 s
  *velocity = speed * 50.0f;
  if (!in_vehicle) return;
  switch (*reinterpret_cast<const int32_t*>(veh + 0x590)) {  // m_nVehicleClass
    case 2:   // quad
    case 9:   // bike
    case 10:  // BMX
      *exposure = 1.3f;
      break;
    case 5:  // boat
      *exposure = 1.1f;
      break;
    case 0:  // automobile
    case 1: {  // monster truck
      // Open to the sky: the game's own open-top cars (CVehicle::IsOpenTopCar:
      // the Comet and the Stallion without their roofs) and those that have
      // none at all.
      using OpenTopFn = bool(__thiscall*)(const void*);
      const auto open_top = reinterpret_cast<OpenTopFn>((*reinterpret_cast<void** const*>(veh))[39]);
      *exposure = open_top(veh) || NoRoof(*reinterpret_cast<const int16_t*>(veh + 0x22)) ? 1.3f : 0.0f;
      break;
    }
    default:  // aircraft, trains, trailers
      *exposure = 0.0f;
      break;
  }
}

bool SkyOpenAbove(V3 p, float height) {
  return LineOfSightClear(p, p + V3{0, 0, height}, true, false, false, true, false, false, false);
}

// ---- puddles

// Hard ground water stands on: much of the map's roads is the default
// surface (Grove Street's), the rest tarmac, pavement and concrete; not
// grass, sand, dirt, rock, water or the like.
bool PuddleGround(uint8_t surface) {
  switch (surface) {
    case 0:                  // default
    case 1: case 2: case 3:  // tarmac
    case 4: case 5:          // pavement
    case 7:                  // concrete
    case 8:                  // painted ground
    case 34:                 // concrete by the beach
    case 85: case 86:        // roadside
    case 89:                 // concrete
    case 138:                // concrete, littered
    case 165:                // concrete floor
      return true;
    default:
      return false;
  }
}

// A puddle somewhere around the camera (all round: it stays where it is as
// you turn), evenly over the ground from 4 to 32 m off.
void TrySpawnPuddle(V3 cam) {
  const float heading = Between(0, 6.2832f);
  const float dist = 4.0f + 28.0f * std::sqrt(Random());
  V3 top{cam.x + std::cos(heading) * dist, cam.y + std::sin(heading) * dist, cam.z + 25.0f};
  ColPoint cp{};
  void* entity = nullptr;
  if (!ProcessVerticalLine(top, cam.z - 40.0f, cp, entity, true, false, false, false, false, false, nullptr)) return;
  if (cp.normal.z < 0.97f || !PuddleGround(cp.surface_b)) return;
  if (std::fabs(cp.point.z - cam.z) > 40.0f) return;
  const float radius = Between(0.6f, 2.2f) * (0.65f + 0.5f * g_wetness);
  for (const Puddle& p : g_puddles) {
    const V3 d = p.pos - cp.point;
    if (Dot(d, d) < (p.radius + radius) * (p.radius + radius) * 0.45f) return;  // (overlapping one)
  }
  if (!SkyOpenAbove(cp.point + V3{0, 0, 0.5f}, 30.0f)) return;  // under a bridge or a roof
  Puddle p{};
  p.pos = cp.point;
  p.normal = cp.normal;
  p.radius = radius;
  p.angle = Between(0, 6.2832f);
  p.alpha = Between(0.65f, 1.0f);
  p.grow = Between(6.0f, 16.0f);
  p.cell = int(Random() * 4) & 3;
  g_puddles.push_back(p);
}

void UpdatePuddles(float dt, float rain, V3 cam) {
  // The ground soaks up in about 40 s of full rain and dries in 3 minutes.
  if (rain > 0.05f)
    g_wetness = std::min(1.0f, g_wetness + dt * rain / 40.0f);
  else
    g_wetness = std::max(0.0f, g_wetness - dt / 180.0f);
  if (!g_set.puddles) return;
  for (Puddle& p : g_puddles) p.age += dt;
  g_puddles.erase(std::remove_if(g_puddles.begin(), g_puddles.end(),
                                 [&](const Puddle& p) {
                                   const V3 d = p.pos - cam;
                                   return Dot(d, d) > 50.0f * 50.0f || g_wetness < 0.02f;  // (left behind: new ones near)
                                 }),
                  g_puddles.end());
  const size_t want = size_t(float(g_set.puddle_count) * std::min(1.0f, g_wetness * 1.3f));
  g_spawn_puddle += dt;
  if (g_spawn_puddle >= 0.12f) {  // a try at a time: they come one by one
    g_spawn_puddle = 0;
    if (g_puddles.size() < want) TrySpawnPuddle(cam);
  }
  // Rings where the rain falls in them, near the camera.
  for (Ring& r : g_rings) r.age += dt;
  g_rings.erase(std::remove_if(g_rings.begin(), g_rings.end(), [](const Ring& r) { return r.age >= r.life; }),
                g_rings.end());
  if (!g_set.ripples || rain < 0.05f || g_puddles.empty()) return;
  g_spawn_ring += dt * 90.0f * rain;
  while (g_spawn_ring >= 1.0f && g_rings.size() < 240) {
    g_spawn_ring -= 1.0f;
    const Puddle& p = g_puddles[size_t(Random() * float(g_puddles.size())) % g_puddles.size()];
    const V3 d = p.pos - cam;
    if (Dot(d, d) > 30.0f * 30.0f || p.age < p.grow * 0.5f) continue;
    const float a = Between(0, 6.2832f), r = std::sqrt(Random()) * p.radius * 0.6f;
    Ring ring{};
    ring.pos = p.pos + V3{std::cos(a) * r, std::sin(a) * r, 0};
    ring.normal = p.normal;
    ring.size = Between(0.14f, 0.3f);
    ring.life = Between(0.45f, 0.8f);
    g_rings.push_back(ring);
  }
  g_spawn_ring = std::min(g_spawn_ring, 4.0f);
}

// A flat quad on the ground, `half` across, turned by `angle`, a little
// above it (more further off, against the depth buffer's coarseness).
void GroundQuad(std::vector<Im3DVertex>& v, std::vector<uint16_t>& idx, V3 pos, V3 normal, float half,
                float angle, float u0, float v0, float u1, float v1, uint32_t colour, float lift) {
  const V3 n = Normalised(normal);
  const V3 ref = std::fabs(n.x) < 0.9f ? V3{1, 0, 0} : V3{0, 1, 0};
  const V3 t0 = Normalised(Cross(n, ref)), t1 = Cross(n, t0);
  const float c = std::cos(angle), s = std::sin(angle);
  const V3 a = (t0 * c + t1 * s) * half, b = (t1 * c - t0 * s) * half;
  const V3 centre = pos + n * lift;
  const uint16_t base = uint16_t(v.size());
  v.push_back({centre - a - b, n, colour, u0, v0});
  v.push_back({centre + a - b, n, colour, u1, v0});
  v.push_back({centre + a + b, n, colour, u1, v1});
  v.push_back({centre - a + b, n, colour, u0, v1});
  for (uint16_t k : {0, 1, 2, 0, 2, 3}) idx.push_back(uint16_t(base + k));
}

void Flush3D(std::vector<Im3DVertex>& v, std::vector<uint16_t>& idx) {
  if (v.empty()) return;
  if (Im3DTransform(v.data(), uint32_t(v.size()), nullptr, kIm3DFlags)) {
    Im3DRenderIndexed(kTriList, idx.data(), int(idx.size()));
    Im3DEnd();
  }
  v.clear();
  idx.clear();
}

void SkyColour(float* r, float* g, float* b) {
  const auto* sky = reinterpret_cast<const uint16_t*>(g_colours + 0x24);  // top r, g, b; bottom r, g, b
  *r = (sky[0] * 0.35f + sky[3] * 0.65f) / 255.0f;
  *g = (sky[1] * 0.35f + sky[4] * 0.65f) / 255.0f;
  *b = (sky[2] * 0.35f + sky[5] * 0.65f) / 255.0f;
}

void DrawPuddles() {
  if (!g_set.puddles || g_puddles.empty() || g_area != 0 || !g_puddle_raster) return;
  const V3 cam = CameraPos();
  float sr, sg, sb;
  SkyColour(&sr, &sg, &sb);
  SavedStates saved;
  Set(kZTest, 1);
  Set(kZWrite, 0);
  Set(kVertexAlpha, 1);
  Set(kSrcBlend, kBlendSrcAlpha);
  Set(kDestBlend, kBlendInvSrcAlpha);
  Set(kCull, 1);  // none
  Set(kTextureFilter, kFilterLinear);
  Set(kTextureAddress, kAddressClamp);
  Set(kAlphaTestFunction, 5);  // greater
  Set(kAlphaTestRef, 2);
  Set(kTextureRaster, reinterpret_cast<uintptr_t>(g_puddle_raster));
  std::vector<Im3DVertex> v;
  std::vector<uint16_t> idx;
  v.reserve(1024);
  idx.reserve(1536);
  const float dry = Smooth(0.0f, 0.35f, g_wetness), size = 0.55f + 0.45f * std::min(1.0f, g_wetness / 0.6f);
  // Each puddle twice: the ground under it darker (wet, water over it), then
  // the sky in it, more the flatter it is seen (as water reflects: a puddle
  // looked down into shows the ground, one further off the sky).
  for (int pass = 0; pass < 2; pass++) {
    for (const Puddle& p : g_puddles) {
      const V3 d = p.pos - cam;
      const float dist = std::sqrt(Dot(d, d));
      const float fade = 1 - Smooth(35.0f, 50.0f, dist);
      const float there = p.alpha * std::min(1.0f, p.age / p.grow) * dry * fade;
      if (there <= 0.01f) continue;
      const float u0 = (p.cell & 1) * 0.5f, v0 = (p.cell >> 1) * 0.5f;
      const float lift = 0.02f + dist * 0.0012f;
      if (pass == 0) {
        GroundQuad(v, idx, p.pos, p.normal, p.radius * size, p.angle, u0, v0, u0 + 0.5f, v0 + 0.5f,
                   Argb(g_set.darken * there, 0.02f, 0.025f, 0.03f), lift);
      } else {
        const float facing = std::fabs(Dot(Normalised(d), Normalised(p.normal)));  // 1: looked straight down at
        const float edge_on = (1 - facing) * (1 - facing);
        const float a = there * g_set.reflection * (0.18f + 0.82f * edge_on);
        if (a <= 0.01f) continue;
        GroundQuad(v, idx, p.pos, p.normal, p.radius * size, p.angle, u0, v0, u0 + 0.5f, v0 + 0.5f,
                   Argb(a, sr, sg, sb), lift + 0.005f);
      }
      if (v.size() >= 1020) Flush3D(v, idx);
    }
    Flush3D(v, idx);
  }
  Flush3D(v, idx);
  if (g_set.ripples && !g_rings.empty() && g_ring_raster) {
    Set(kTextureRaster, reinterpret_cast<uintptr_t>(g_ring_raster));
    for (const Ring& r : g_rings) {
      const float t = r.age / r.life;
      const V3 d = r.pos - cam;
      const float dist = std::sqrt(Dot(d, d));
      const float a = 0.7f * (1 - t) * dry * (1 - Smooth(18.0f, 30.0f, dist));
      if (a <= 0.01f) continue;
      GroundQuad(v, idx, r.pos, r.normal, r.size * (0.25f + 0.75f * t), 0, 0, 0, 1, 1,
                 Argb(a, 0.55f + sr * 0.45f, 0.55f + sg * 0.45f, 0.6f + sb * 0.4f), 0.03f + dist * 0.0012f);
      if (v.size() >= 1020) Flush3D(v, idx);
    }
    Flush3D(v, idx);
  }
}

// ---- drops on the screen

void UpdateDrops(float dt, float rain) {
  for (Drop& d : g_drops) {
    d.age += dt;
    if (d.age > d.slide_after) {
      d.x += d.vx * dt;
      d.y += d.vy * dt;
    }
  }
  g_drops.erase(std::remove_if(g_drops.begin(), g_drops.end(),
                               [](const Drop& d) { return d.age >= d.life || d.y > 1.1f || d.x < -0.1f || d.x > 1.1f; }),
                g_drops.end());
  if (!g_set.drops) return;
  const V3 cam = CameraPos();
  g_cover_check -= dt;
  if (g_cover_check <= 0) {  // under a roof, a bridge, in a tunnel: none
    g_cover_check = 0.25f;
    g_covered = CamNoRain() || PlayerNoRain() || !SkyOpenAbove(cam, 25.0f);
  }
  if (rain < 0.05f || g_covered || g_area != 0 || g_underwater > 0.0f || g_cutscene) return;
  V3 velocity;
  float exposure;
  PlayerExposure(&velocity, &exposure);
  if (exposure <= 0) return;
  const float speed = std::sqrt(Dot(velocity, velocity));
  const float look = std::clamp(0.55f + CameraForward().z * 1.2f, 0.1f, 1.4f);  // looking up, more
  g_spawn_drop += dt * 26.0f * rain * exposure * look * (1 + speed / 18.0f) * g_set.drop_amount;
  const float lateral = Dot(velocity, CameraRight());  // the player's own sideways movement on the screen
  const float h = float(std::max(g_screen_h, 1));
  while (g_spawn_drop >= 1.0f) {
    g_spawn_drop -= 1.0f;
    if (g_drops.size() >= 160) continue;
    Drop d{};
    d.x = Random();
    d.y = Random() * 0.95f;
    const bool big = Random() < 0.12f;
    d.size = h * (big ? Between(0.018f, 0.028f) : Between(0.006f, 0.016f)) * g_set.drop_size;
    d.life = Between(1.2f, 3.4f) / (1 + speed / 25.0f);
    // Big drops, and all of them when moving, run: down, faster with speed,
    // and aside against the sideways movement and out from the middle.
    const bool runs = big || speed > 4.0f || Random() < 0.2f;
    d.slide_after = runs ? Between(0.15f, 0.9f) : 1e9f;
    d.vy = (0.025f + 0.01f * speed) * (big ? 1.3f : 1.0f);
    d.vx = -lateral * 0.004f + (d.x - 0.5f) * speed * 0.004f;
    g_drops.push_back(d);
  }
}

// Blood at `at` (a particle of it, Fx_c::AddBlood: a spurt is several):
// within 9 m of the camera (the player and what's around him, the camera
// being a few metres behind), its share of drops, more the closer (a spurt
// at 7 m some 3, at 2 m some 10); not behind the camera, in a cutscene,
// paused or under water.
float g_spawn_blood = 0;  // (the shares carried over: a particle's alone may be under one drop)
void BloodAt(const V3& at) {
  if (!g_set.blood || g_cutscene || g_code_pause || g_user_pause || g_underwater > 0.0f) return;
  const V3 d = at - CameraPos();
  const float dist = std::sqrt(Dot(d, d));
  static bool told = false;  // (once: the log says blood reaches it)
  if (!told) {
    told = true;
    char line[80];
    std::snprintf(line, sizeof line, "RainFX: blood %.1f m from the camera\n", dist);
    OutputDebugStringA(line);
  }
  if (dist > 9.0f || Dot(d, CameraForward()) < 0) return;
  const float closeness = 1 - dist / 9.0f;
  g_spawn_blood += closeness * 1.5f + Random() * 0.3f;
  int blood = 0;
  for (const Drop& x : g_drops) blood += x.blood;
  const float h = float(std::max(g_screen_h, 1));
  for (; g_spawn_blood >= 1.0f; g_spawn_blood -= 1.0f, blood++) {
    if (blood >= 48) continue;
    Drop b{};
    b.blood = true;
    b.x = Random();
    b.y = Random() * 0.9f;
    b.size = h * Between(0.01f, 0.026f + 0.012f * closeness);
    b.life = Between(2.0f, 4.0f);
    b.slide_after = Between(0.4f, 1.4f);  // they gather, then run
    b.vy = Between(0.01f, 0.03f);
    b.vx = 0;
    g_drops.push_back(b);
  }
}

// One kind of drop (the rain's or the blood's), with its texture.
void DrawDropsOf(bool blood, RwRaster* raster, float w, float h, float z) {
  if (!raster) return;
  Set(kTextureRaster, reinterpret_cast<uintptr_t>(raster));
  std::vector<Im2DVertex> v;
  std::vector<uint16_t> idx;
  v.reserve(4 * g_drops.size());
  idx.reserve(6 * g_drops.size());
  for (const Drop& d : g_drops) {
    if (d.blood != blood) continue;
    const float a = Smooth(0.0f, 0.12f, d.age) * (1 - Smooth(d.life - 0.6f, d.life, d.age));
    if (a <= 0.01f) continue;
    const float cx = d.x * w, cy = d.y * h, r = d.size * 0.5f;
    // A running drop is a little longer than it is wide.
    const float ry = d.age > d.slide_after ? r * 1.25f : r;
    const uint32_t colour = Argb(a, 1, 1, 1);
    const uint16_t base = uint16_t(v.size());
    v.push_back({cx - r, cy - ry, z, 1, colour, 0, 0});
    v.push_back({cx + r, cy - ry, z, 1, colour, 1, 0});
    v.push_back({cx + r, cy + ry, z, 1, colour, 1, 1});
    v.push_back({cx - r, cy + ry, z, 1, colour, 0, 1});
    for (uint16_t k : {0, 1, 2, 0, 2, 3}) idx.push_back(uint16_t(base + k));
  }
  if (!v.empty()) Im2DIndexed()(kTriList, v.data(), int(v.size()), idx.data(), int(idx.size()));
}

void DrawDrops() {
  if (g_drops.empty()) return;
  SavedStates saved;
  Set(kZTest, 0);
  Set(kZWrite, 0);
  Set(kVertexAlpha, 1);
  Set(kSrcBlend, kBlendSrcAlpha);
  Set(kDestBlend, kBlendInvSrcAlpha);
  Set(kFog, 0);
  Set(kCull, 1);
  Set(kTextureFilter, kFilterLinear);
  Set(kTextureAddress, kAddressClamp);
  Set(kAlphaTestFunction, 5);
  Set(kAlphaTestRef, 2);
  const float w = float(g_screen_w), h = float(g_screen_h), z = NearScreenZ();
  DrawDropsOf(false, g_drop_raster, w, h, z);
  DrawDropsOf(true, g_blood_raster, w, h, z);
}

// ---- the frame

void Update() {
  const uint32_t now = g_time_ms;
  float dt = g_last_ms ? float(now - g_last_ms) / 1000.0f : 0.0f;
  g_last_ms = now;
  if (g_code_pause || g_user_pause || dt <= 0) return;
  dt = std::min(dt, 0.1f);
  const float rain = RainNow();
  const V3 cam = CameraPos();
  UpdatePuddles(dt, g_area == 0 ? rain : 0.0f, cam);
  UpdateDrops(dt, rain);
}

void(__cdecl* g_reflections_next)() = nullptr;
void(__cdecl* g_hud_next)() = nullptr;
// FxSystem_c::AddParticle (a __thiscall: __fastcall with edx unused).
using AddParticleFn = void*(__fastcall*)(void* self, void* edx, V3* at, V3* velocity, float a, void* mult, float b,
                                         float brightness, float c, uint8_t d);
AddParticleFn g_blood_next = nullptr;

void __cdecl ReflectionsHook() {  // in RenderScene, after the roads
  MakeTextures();
  DrawPuddles();
  g_reflections_next();
}

void InstallBlood();

void __cdecl HudHook() {  // in Render2dStuff, before the HUD
  static bool blood_checked = false;
  if (!blood_checked) {  // (the first frame in a game: every plugin is in by then)
    blood_checked = true;
    InstallBlood();
  }
  MakeTextures();
  Update();
  DrawDrops();
  g_hud_next();
}

void* __fastcall BloodHook(void* self, void* edx, V3* at, V3* velocity, float a, void* mult, float b, float brightness,
                           float c, uint8_t d) {  // in Fx_c::AddBlood: each blood particle
  if (at) BloodAt(*at);
  return g_blood_next(self, edx, at, velocity, a, mult, b, brightness, c, d);
}

// ---- hooking

constexpr uintptr_t kReflectionsCall = 0x0053DFD8;  // RenderScene: CCoronas::RenderReflections
constexpr uintptr_t kHudCall = 0x0053E4FF;          // Render2dStuff: CHud::Draw
constexpr uintptr_t kBloodCall = 0x0049EC92;        // Fx_c::AddBlood: FxSystem_c::AddParticle (prt_blood)

uintptr_t CallTarget(uintptr_t at) {
  const auto* p = reinterpret_cast<const uint8_t*>(at);
  int32_t rel;
  std::memcpy(&rel, p + 1, 4);
  return p[0] == 0xE8 ? at + 5 + uintptr_t(rel) : 0;
}
void Redirect(uintptr_t at, void* to) {
  DWORD old;
  VirtualProtect(reinterpret_cast<void*>(at), 5, PAGE_EXECUTE_READWRITE, &old);
  const int32_t rel = int32_t(reinterpret_cast<uintptr_t>(to) - (at + 5));
  std::memcpy(reinterpret_cast<uint8_t*>(at) + 1, &rel, 4);
  VirtualProtect(reinterpret_cast<void*>(at), 5, old, &old);
  FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(at), 5);
}

void Install() {
  const uintptr_t reflections = CallTarget(kReflectionsCall), hud = CallTarget(kHudCall);
  if (!reflections || !hud) return;  // (not the game RainFX knows: nothing done)
  g_reflections_next = reinterpret_cast<void(__cdecl*)()>(reflections);
  g_hud_next = reinterpret_cast<void(__cdecl*)()>(hud);
  Redirect(kReflectionsCall, reinterpret_cast<void*>(&ReflectionsHook));
  Redirect(kHudCall, reinterpret_cast<void*>(&HudHook));
  InstallBlood();
}

// The blood particle's call: taken as RainFX loads, and again on the first
// frame in a game if another plugin took it since without going on to what
// was there (SkyGfx's water drops call the game's own): RainFX then goes on
// to that plugin's, whichever loaded first, and the call holds RainFX's own.
void InstallBlood() {
  const uintptr_t blood = CallTarget(kBloodCall);
  if (!blood || blood == reinterpret_cast<uintptr_t>(&BloodHook)) return;
  g_blood_next = reinterpret_cast<AddParticleFn>(blood);
  Redirect(kBloodCall, reinterpret_cast<void*>(&BloodHook));
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
  if (reason == DLL_PROCESS_ATTACH) {
    DisableThreadLibraryCalls(module);
    ReadSettings(module);
    g_seed ^= GetTickCount() | 1;
    Install();
  }
  return TRUE;
}
