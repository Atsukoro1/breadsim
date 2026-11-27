// Small lit renderer on top of raylib: a few unit meshes drawn with one
// shader, plus text in a real font.
#pragma once

#include <cmath>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include <raylib.h>
#include <raymath.h>
#include <rlgl.h>

namespace gfx {

#ifdef __EMSCRIPTEN__
#define BSIM_GLSL_VS "#version 100\nattribute vec3 vertexPosition;\nattribute vec3 vertexNormal;\nvarying vec3 fragPos;\nvarying vec3 fragNormal;\n"
#define BSIM_GLSL_FS "#version 100\nprecision mediump float;\nvarying vec3 fragPos;\nvarying vec3 fragNormal;\n#define finalColor gl_FragColor\n"
#else
#define BSIM_GLSL_VS "#version 330\nin vec3 vertexPosition;\nin vec3 vertexNormal;\nout vec3 fragPos;\nout vec3 fragNormal;\n"
#define BSIM_GLSL_FS "#version 330\nin vec3 fragPos;\nin vec3 fragNormal;\nout vec4 finalColor;\n"
#endif

inline const char* const kVertexShader = BSIM_GLSL_VS R"(
uniform mat4 mvp;
uniform mat4 matModel;
uniform mat4 matNormal;
void main() {
  fragPos = vec3(matModel * vec4(vertexPosition, 1.0));
  fragNormal = normalize(vec3(matNormal * vec4(vertexNormal, 0.0)));
  gl_Position = mvp * vec4(vertexPosition, 1.0);
}
)";

// A key light, a weak fill from the other side, sky/ground ambient and a
// highlight whose strength is the material's gloss. `emissive` fades from
// fully lit (0) to pure colour (1) for things that glow.
inline const char* const kFragmentShader = BSIM_GLSL_FS R"(
uniform vec4 colDiffuse;
uniform vec3 viewPos;
uniform vec3 lightDir;
uniform float emissive;
uniform float gloss;
void main() {
  vec3 n = normalize(fragNormal);
  vec3 l = normalize(-lightDir);
  vec3 v = normalize(viewPos - fragPos);
  float key = max(dot(n, l), 0.0);
  float fill = max(dot(n, normalize(vec3(0.6, 0.35, 0.7))), 0.0);
  vec3 ambient = mix(vec3(0.20, 0.19, 0.22), vec3(0.42, 0.45, 0.52), 0.5 + 0.5 * n.y);
  vec3 h = normalize(l + v);
  float highlight = pow(max(dot(n, h), 0.0), mix(18.0, 90.0, gloss)) * gloss;
  float rim = pow(1.0 - max(dot(n, v), 0.0), 3.0) * 0.10;
  vec3 lit = colDiffuse.rgb * (ambient + key * vec3(0.74, 0.70, 0.62) + fill * vec3(0.14, 0.16, 0.20))
           + vec3(highlight) + vec3(rim);
  finalColor = vec4(mix(lit, colDiffuse.rgb, emissive), colDiffuse.a);
}
)";

inline Color rgb(unsigned hex, float scale = 1.0f, unsigned char alpha = 255) {
  auto ch = [&](unsigned v) { return (unsigned char)std::fmin(255.0f, float(v & 0xFF) * scale); };
  return {ch(hex >> 16), ch(hex >> 8), ch(hex), alpha};
}

// An upright prism (y from 0 to 1) over a convex outline given counter-clockwise
// in (x, z). `smooth[i]` says whether the side from point i to i+1 is part of
// a curve (normals follow the outline) or a flat face.
inline Mesh prismMesh(const std::vector<Vector2>& outline, const std::vector<bool>& smooth) {
  const int n = int(outline.size());
  std::vector<Vector3> positions, normals;
  auto tri = [&](Vector3 a, Vector3 b, Vector3 c, Vector3 na, Vector3 nb, Vector3 nc) {
    positions.insert(positions.end(), {a, b, c});
    normals.insert(normals.end(), {na, nb, nc});
  };
  for (int i = 0; i < n; ++i) {
    const Vector2 p = outline[i], q = outline[(i + 1) % n];
    const Vector3 flat = Vector3Normalize({-(q.y - p.y), 0.0f, q.x - p.x});  // outward for this winding
    const Vector3 np = smooth[i] ? Vector3Normalize({p.x, 0.0f, p.y}) : flat;
    const Vector3 nq = smooth[i] ? Vector3Normalize({q.x, 0.0f, q.y}) : flat;
    const Vector3 p0 = {p.x, 0, p.y}, p1 = {p.x, 1, p.y}, q0 = {q.x, 0, q.y}, q1 = {q.x, 1, q.y};
    tri(p0, p1, q1, np, np, nq);
    tri(p0, q1, q0, np, nq, nq);
    tri({0, 1, 0}, q1, p1, {0, 1, 0}, {0, 1, 0}, {0, 1, 0});     // top
    tri({0, 0, 0}, p0, q0, {0, -1, 0}, {0, -1, 0}, {0, -1, 0});  // bottom
  }
  Mesh mesh{};
  mesh.vertexCount = int(positions.size());
  mesh.triangleCount = mesh.vertexCount / 3;
  mesh.vertices = (float*)MemAlloc(sizeof(float) * 3 * positions.size());
  mesh.normals = (float*)MemAlloc(sizeof(float) * 3 * positions.size());
  std::memcpy(mesh.vertices, positions.data(), sizeof(float) * 3 * positions.size());
  std::memcpy(mesh.normals, normals.data(), sizeof(float) * 3 * positions.size());
  UploadMesh(&mesh, false);
  return mesh;
}

// Geometry merged ahead of time: one mesh per material, drawn in the order the materials first
// appeared, each with the depth test as it was then. See Renderer::beginBake.
struct Baked {
  struct Batch {
    Mesh mesh{};
    Color color{};
    float emissive = 0.0f, gloss = 0.25f;
    bool depthTest = true;
  };
  std::vector<Batch> batches;
  bool empty() const { return batches.empty(); }
  void unload() {
    for (Batch& b : batches) UnloadMesh(b.mesh);
    batches.clear();
  }
};

struct Renderer {
  Shader shader{};
  Mesh cube{}, cylinder{}, sphere{}, dome{}, dShape{};
  Material material{};
  int locEmissive = -1, locGloss = -1, locLight = -1, locView = -1;
  Font font{}, bold{}, mono{};
  bool ownFont = false;

  void load(const char* fontPath, const char* boldPath, const char* monoPath) {
    shader = LoadShaderFromMemory(kVertexShader, kFragmentShader);
    locEmissive = GetShaderLocation(shader, "emissive");
    locGloss = GetShaderLocation(shader, "gloss");
    locLight = GetShaderLocation(shader, "lightDir");
    locView = GetShaderLocation(shader, "viewPos");
    cube = GenMeshCube(1, 1, 1);
    cylinder = GenMeshCylinder(1, 1, 28);  // radius 1, from y = 0 to y = 1
    sphere = GenMeshSphere(1, 16, 28);
    dome = GenMeshHemiSphere(1, 12, 28);   // upper half, base at y = 0

    // TO-92 transistor body: a circle with one side cut flat (the flat faces -z).
    std::vector<Vector2> outline;
    std::vector<bool> smooth;
    const float cut = std::asin(-0.55f);
    const int steps = 20;
    for (int i = 0; i <= steps; ++i) {
      const float t = cut + (PI - 2.0f * cut) * float(i) / steps;
      outline.push_back({-std::cos(t), std::sin(t)});  // counter-clockwise seen from above
      smooth.push_back(i < steps);
    }
    dShape = prismMesh(outline, smooth);

    material = LoadMaterialDefault();
    material.shader = shader;
    const Vector3 light = Vector3Normalize({-0.45f, -1.0f, -0.35f});
    SetShaderValue(shader, locLight, &light, SHADER_UNIFORM_VEC3);

    // ASCII plus the few symbols the interface needs.
    std::vector<int> glyphs;
    for (int c = 32; c < 127; ++c) glyphs.push_back(c);
    for (int c : {0x3A9, 0xB5, 0xB7, 0x2013, 0x2192, 0xD7, 0x2026, 0x2212}) glyphs.push_back(c);  // Ω µ · – → × … −
    font = bold = GetFontDefault();
    auto loadFont = [&](const char* path, Font& into) {
      if (!FileExists(path)) return false;
      const Font loaded = LoadFontEx(path, 44, glyphs.data(), int(glyphs.size()));
      if (loaded.texture.id == 0) return false;
      into = loaded;
      GenTextureMipmaps(&into.texture);
      SetTextureFilter(into.texture, TEXTURE_FILTER_TRILINEAR);
      return true;
    };
    ownFont = loadFont(fontPath, font);
    if (!ownFont || !loadFont(boldPath, bold)) bold = font;
    if (!loadFont(monoPath, mono)) mono = font;
  }

  void begin(const Camera3D& camera) const { SetShaderValue(shader, locView, &camera.position, SHADER_UNIFORM_VEC3); }

  // gloss: 0 matte plastic, about 0.25 ordinary, towards 1 polished metal.
  int drawCalls = 0;  // since the last frame began; for measuring

  // ---- baking ----
  // Between beginBake() and endBake(), draw() does not draw: it adds the shape, already moved into
  // place, to a mesh for its material. A scene of a thousand boxes then costs a dozen draw calls.
  void beginBake() {
    baking_ = true;
    pending_.clear();
  }
  Baked endBake() {
    baking_ = false;
    Baked out;
    for (Pending& p : pending_) {
      Baked::Batch b;
      b.color = p.color, b.emissive = p.emissive, b.gloss = p.gloss, b.depthTest = p.depthTest;
      b.mesh.vertexCount = int(p.positions.size() / 3);
      b.mesh.triangleCount = b.mesh.vertexCount / 3;
      b.mesh.vertices = (float*)MemAlloc(unsigned(sizeof(float) * p.positions.size()));
      b.mesh.normals = (float*)MemAlloc(unsigned(sizeof(float) * p.normals.size()));
      std::memcpy(b.mesh.vertices, p.positions.data(), sizeof(float) * p.positions.size());
      std::memcpy(b.mesh.normals, p.normals.data(), sizeof(float) * p.normals.size());
      UploadMesh(&b.mesh, false);
      out.batches.push_back(b);
    }
    pending_.clear();
    return out;
  }
  void draw(const Baked& baked) {
    for (const Baked::Batch& b : baked.batches) {
      depthTest(b.depthTest);
      draw(b.mesh, MatrixIdentity(), b.color, b.emissive, b.gloss);
    }
    depthTest(true);
  }
  // Turns the depth test on or off: at once when drawing, for what follows when baking.
  void depthTest(bool on) {
    if (baking_) {
      bakingDepth_ = on;
      return;
    }
    rlDrawRenderBatchActive();
    if (on) rlEnableDepthTest();
    else rlDisableDepthTest();
  }

  void draw(const Mesh& mesh, Matrix transform, Color color, float emissive = 0.0f, float gloss = 0.25f) {
    if (baking_) {
      bake(mesh, transform, color, emissive, gloss);
      return;
    }
    ++drawCalls;
    material.maps[MATERIAL_MAP_DIFFUSE].color = color;
    SetShaderValue(shader, locEmissive, &emissive, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader, locGloss, &gloss, SHADER_UNIFORM_FLOAT);
    DrawMesh(mesh, material, transform);
  }

  static Matrix place(Vector3 scale, Matrix rotation, Vector3 at) {
    return MatrixMultiply(MatrixMultiply(MatrixScale(scale.x, scale.y, scale.z), rotation), MatrixTranslate(at.x, at.y, at.z));
  }

  // Rotation about the vertical that turns +x toward the horizontal direction a -> b.
  static Matrix heading(Vector3 a, Vector3 b) {
    Vector3 dir = {b.x - a.x, 0.0f, b.z - a.z};
    if (Vector3Length(dir) < 1e-4f) return MatrixIdentity();
    dir = Vector3Normalize(dir);
    if (dir.x < -0.9999f) return MatrixRotateY(PI);
    return QuaternionToMatrix(QuaternionFromVector3ToVector3({1, 0, 0}, dir));
  }

  void box(Vector3 centre, Vector3 size, Color color, float emissive = 0.0f, float gloss = 0.25f) {
    draw(cube, place(size, MatrixIdentity(), centre), color, emissive, gloss);
  }

  // A box whose long (x) side lies along the horizontal direction from a to b, centred between them at height y.
  void boxAlong(Vector3 a, Vector3 b, float y, Vector3 size, Color color, float gloss = 0.25f) {
    const Vector3 mid = Vector3Lerp(a, b, 0.5f);
    draw(cube, place(size, heading(a, b), {mid.x, y, mid.z}), color, 0.0f, gloss);
  }

  void rod(Vector3 a, Vector3 b, float radius, Color color, float emissive = 0.0f, float gloss = 0.25f) {
    if (b.y < a.y) std::swap(a, b);  // a rod looks the same both ways; this avoids the straight-down case
    const Vector3 d = Vector3Subtract(b, a);
    const float length = Vector3Length(d);
    if (length < 1e-5f) return;
    const Matrix rot = QuaternionToMatrix(QuaternionFromVector3ToVector3({0, 1, 0}, Vector3Scale(d, 1.0f / length)));
    draw(cylinder, place({radius, length, radius}, rot, a), color, emissive, gloss);
  }

  void ball(Vector3 centre, float radius, Color color, float emissive = 0.0f, float gloss = 0.25f) {
    draw(sphere, place({radius, radius, radius}, MatrixIdentity(), centre), color, emissive, gloss);
  }

  void halfBall(Vector3 base, float radius, Color color, float emissive = 0.0f, float gloss = 0.25f) {
    draw(dome, place({radius, radius, radius}, MatrixIdentity(), base), color, emissive, gloss);
  }

  // The D-shaped prism standing on `base`, its flat face turned toward `facing`.
  void dPrism(Vector3 base, float radius, float height, Vector3 facing, Color color, float gloss = 0.25f) {
    // The mesh's flat faces -z; heading() turns +x, so aim +x a quarter turn away from `facing`.
    const Vector3 side = {facing.z, 0.0f, -facing.x};
    rlDisableBackfaceCulling();  // the hand-built mesh is drawn whichever way its triangles wind
    draw(dShape, place({radius, height, radius}, heading({0, 0, 0}, side), base), color, 0.0f, gloss);
    rlEnableBackfaceCulling();
  }

 private:
  struct Pending {
    Color color;
    float emissive, gloss;
    bool depthTest;
    std::vector<float> positions, normals;
  };
  bool baking_ = false, bakingDepth_ = true;
  std::vector<Pending> pending_;

  void bake(const Mesh& mesh, Matrix transform, Color color, float emissive, float gloss) {
    Pending* into = nullptr;
    for (Pending& p : pending_)
      if (p.color.r == color.r && p.color.g == color.g && p.color.b == color.b && p.color.a == color.a && p.emissive == emissive &&
          p.gloss == gloss && p.depthTest == bakingDepth_)
        into = &p;
    if (!into) {
      pending_.push_back({color, emissive, gloss, bakingDepth_, {}, {}});
      into = &pending_.back();
    }
    // Normals go through the inverse transpose, so non-uniform scaling keeps them square to the faces.
    const Matrix normalMatrix = MatrixTranspose(MatrixInvert(transform));
    auto add = [&](int v) {
      const Vector3 p = Vector3Transform({mesh.vertices[3 * v], mesh.vertices[3 * v + 1], mesh.vertices[3 * v + 2]}, transform);
      Vector3 n = {mesh.normals[3 * v], mesh.normals[3 * v + 1], mesh.normals[3 * v + 2]};
      n = Vector3Normalize({normalMatrix.m0 * n.x + normalMatrix.m4 * n.y + normalMatrix.m8 * n.z,
                            normalMatrix.m1 * n.x + normalMatrix.m5 * n.y + normalMatrix.m9 * n.z,
                            normalMatrix.m2 * n.x + normalMatrix.m6 * n.y + normalMatrix.m10 * n.z});
      into->positions.insert(into->positions.end(), {p.x, p.y, p.z});
      into->normals.insert(into->normals.end(), {n.x, n.y, n.z});
    };
    if (mesh.indices)
      for (int i = 0; i < mesh.triangleCount * 3; ++i) add(mesh.indices[i]);
    else
      for (int v = 0; v < mesh.vertexCount; ++v) add(v);
  }

 public:
  void text(const char* s, float x, float y, float size, Color color, bool heavy = false) const {
    DrawTextEx(heavy ? bold : font, s, {std::round(x), std::round(y)}, size, ownFont ? 0.0f : size / 10.0f, color);
  }
  // Program text, in the fixed-width font. Every character is codeAdvance() wide.
  void code(const char* s, float x, float y, float size, Color color) const {
    DrawTextEx(mono, s, {std::round(x), std::round(y)}, size, 0.0f, color);
  }
  float codeAdvance(float size) const { return MeasureTextEx(mono, "MMMMMMMMMM", size, 0.0f).x / 10.0f; }
  // Bold text is wider: measure with the font it will be drawn in.
  float width(const char* s, float size, bool heavy = false) const {
    return MeasureTextEx(heavy ? bold : font, s, size, ownFont ? 0.0f : size / 10.0f).x;
  }
  // Shortens text with an ellipsis until it fits.
  std::string fit(const std::string& s, float size, float maxWidth, bool heavy = false) const {
    if (width(s.c_str(), size, heavy) <= maxWidth) return s;
    std::string out = s;
    while (!out.empty() && width((out + ellipsis()).c_str(), size, heavy) > maxWidth) out.pop_back();
    return out + ellipsis();
  }

  // Symbols that only exist in the loaded font.
  const char* ohm() const { return ownFont ? "\xCE\xA9" : "ohm"; }
  const char* micro() const { return ownFont ? "\xC2\xB5" : "u"; }
  const char* ellipsis() const { return ownFont ? "\xE2\x80\xA6" : "..."; }
  const char* minus() const { return ownFont ? "\xE2\x88\x92" : "-"; }
};

}  // namespace gfx
