/* =====================================================================
   BMW M4 2021 - PBR + Cielo Tramonto Dinamico (tutto procedurale GLSL)
   Approccio ispirato a BucoNeroV1: niente cubemap CPU, il cielo e una
   FUNZIONE ANALITICA GLSL condivisa da cupola e riflessioni (IBL).
   ===================================================================== */
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include <stdio.h>
#include <math.h>

#include "matdata.h"

// Vernici (tasti 1-5) - applicate solo al materiale carrozzeria (mat 0)
static const Color PAINT_OPTS[5] = {
    { 25,  25,  28, 255 },  // 1: Nero Carbonio
    { 30,  60, 140, 255 },  // 2: Blu Marina Bay (default)
    { 185, 165, 140, 255 }, // 3: Argento Frozen
    { 150,  25,  35, 255 }, // 4: Rosso San Marino
    { 240, 140,  50, 255 }  // 5: Arancio Tramonto
};
static int paintIdx = 1;

/* ---- Funzione cielo condivisa: scattering Rayleigh+Mie semplificato ---- */
#define GLSL_SKY \
"vec3 SkyColor(vec3 d, vec3 sd){\n" \
"  float sunDot = max(dot(d, sd), 0.0);\n" \
"  float day = smoothstep(-0.08, 0.18, sd.y);\n" \
"  float warm = 1.0 - smoothstep(0.0, 0.30, sd.y);\n" \
"  float up = max(d.y, 0.0);\n" \
"  vec3 zenith  = mix(vec3(0.012,0.018,0.05), vec3(0.10,0.28,0.70), day);\n" \
"  vec3 horizon = mix(vec3(0.015,0.02,0.045),\n" \
"                     mix(vec3(0.55,0.60,0.68), vec3(1.0,0.45,0.14), warm), day);\n" \
"  float hb = pow(1.0 - up, 3.0);\n" \
"  vec3 col = mix(zenith, horizon, hb);\n" \
"  col += vec3(1.0,0.55,0.18) * pow(sunDot, 6.0) * (0.25 + 2.5*warm) * day;\n" \
"  col += vec3(1.0,0.40,0.10) * pow(sunDot, 2.0) * 0.22 * warm * day;\n" \
"  float disk = smoothstep(0.9996, 0.99995, sunDot);\n" \
"  vec3 sunCol = mix(vec3(1.0,0.85,0.60), vec3(1.0,0.35,0.08), warm);\n" \
"  col += sunCol * disk * 18.0 * day;\n" \
"  col += sunCol * pow(sunDot, 60.0) * 1.5 * day;\n" \
"  return col;\n" \
"}\n"

static const char *skyVS =
    "#version 330\n"
    "in vec3 vertexPosition;\n"
    "in vec2 vertexTexCoord;\n"
    "out vec2 fragUV;\n"
    "uniform mat4 mvp;\n"
    "void main(){ fragUV = vertexTexCoord; gl_Position = mvp*vec4(vertexPosition,1.0); }\n";

static const char *skyFS =
    "#version 330\n"
    "in vec2 fragUV;\n"
    "out vec4 finalColor;\n"
    "uniform vec2 uRes;\n"
    "uniform vec3 uCamPos;\n"
    "uniform vec3 uCamF;\n"
    "uniform vec3 uCamR;\n"
    "uniform vec3 uCamU;\n"
    "uniform vec3 uSunDir;\n"
    GLSL_SKY
    "void main(){\n"
    "  vec2 uv = (gl_FragCoord.xy - 0.5*uRes) / uRes.y;\n"
    "  vec3 d = normalize(uCamF*1.4 + uCamR*uv.x + uCamU*uv.y);\n"
    "  vec3 col = SkyColor(d, uSunDir);\n"
    "  float day = smoothstep(-0.08, 0.18, uSunDir.y);\n"
    "  vec3 c = floor(d*300.0);\n"
    "  float s = fract(sin(dot(c,vec3(12.9898,78.233,45.164)))*43758.5453);\n"
    "  vec3 sc = mix(vec3(1.0,0.8,0.6), vec3(0.7,0.85,1.0), fract(s*91.7));\n"
    "  col += (1.0-day)*step(0.9975,s)*(s-0.9975)*400.0*sc;\n"
    "  col = col/(col+1.0)*1.5;\n"
    "  col = pow(clamp(col,0.0,1.0), vec3(1.0/2.2));\n"
    "  finalColor = vec4(col, 1.0);\n"
    "}\n";

static const char *pbrVS =
    "#version 330\n"
    "in vec3 vertexPosition;\n"
    "in vec2 vertexTexCoord;\n"
    "in vec3 vertexNormal;\n"
    "out vec2 fragUV;\n"
    "out vec3 fragNormalW;\n"
    "out vec3 fragPosW;\n"
    "uniform mat4 mvp;\n"
    "uniform mat4 matModel;\n"
    "void main(){\n"
    "  fragUV = vertexTexCoord;\n"
    "  fragNormalW = normalize(mat3(matModel) * vertexNormal);\n"
    "  fragPosW = vec3(matModel * vec4(vertexPosition,1.0));\n"
    "  gl_Position = mvp * vec4(vertexPosition,1.0);\n"
    "}\n";

static const char *pbrFS =
    "#version 330\n"
    "in vec2 fragUV;\n"
    "in vec3 fragNormalW;\n"
    "in vec3 fragPosW;\n"
    "out vec4 finalColor;\n"
    "uniform sampler2D texture0;\n"
    "uniform vec4 uBaseColor;\n"
    "uniform float uMetallic;\n"
    "uniform float uRoughness;\n"
    "uniform float uClearcoat;\n"
    "uniform float uClearcoatRough;\n"
    "uniform vec3 uEmissive;\n"
    "uniform float uEmStrength;\n"
    "uniform vec3 uCamPos;\n"
    "uniform vec3 uSunDir;\n"
    "uniform vec3 uSunColor;\n"
    "uniform vec3 uPaint;\n"
    "uniform float uTint;\n"
    "const float PI = 3.14159265;\n"
    GLSL_SKY
    "float D_GGX(float NoH,float a){ float a2=a*a; float d=(NoH*NoH)*(a2-1.0)+1.0; return a2/(PI*d*d); }\n"
    "float G_Smith(float NoV,float NoL,float k){ return (NoL/(NoL*(1.0-k)+k))*(NoV/(NoV*(1.0-k)+k)); }\n"
    "vec3 F_Schlick(float u,vec3 F0){ return F0 + (1.0-F0)*pow(1.0-u,5.0); }\n"
    "void main(){\n"
    "  vec4 tex = texture(texture0, fragUV);\n"
    "  float hasTex = step(0.5, tex.a);\n"
    "  vec3 base = mix(uBaseColor.rgb, tex.rgb*uBaseColor.rgb, hasTex);\n"
    "  if (uTint > 0.5) base = uPaint;\n"
    "  if (uBaseColor.a < 0.5) discard;\n"
    "  base = pow(base, vec3(2.2));\n"
    "  float metallic = clamp(uMetallic, 0.0, 1.0);\n"
    "  float rough = clamp(uRoughness, 0.045, 1.0);\n"
    "  vec3 N = normalize(fragNormalW);\n"
    "  vec3 V = normalize(uCamPos - fragPosW);\n"
    "  float NoV = max(dot(N,V), 0.0);\n"
    "  vec3 L = normalize(uSunDir);\n"
    "  vec3 H = normalize(L+V);\n"
    "  float NoL = max(dot(N,L),0.0);\n"
    "  float NoH = max(dot(N,H),0.0);\n"
    "  float HoV = max(dot(H,V),0.0);\n"
    "  vec3 F0 = mix(vec3(0.04), base, metallic);\n"
    "  vec3 F = F_Schlick(HoV, F0);\n"
    "  float D = D_GGX(NoH, rough);\n"
    "  float G = G_Smith(NoV, NoL, rough*rough*0.5 + 0.05);\n"
    "  vec3 spec = F * D * G / max(4.0*NoV*max(NoL,0.001), 0.001);\n"
    "  vec3 kd = (vec3(1.0)-F) * (1.0-metallic);\n"
    "  vec3 direct = (kd*base/PI + spec) * uSunColor * NoL * 3.0;\n"
    "  vec3 R = reflect(-V, N);\n"
    "  vec3 skyR = SkyColor(R, uSunDir);\n"
    "  float fr = pow(1.0-NoV, 5.0);\n"
    "  vec3 Fenv = F0 + (max(vec3(1.0-rough), F0) - F0) * fr;\n"
    "  vec3 amb = SkyColor(N, uSunDir)*0.5 + vec3(0.015);\n"
    "  vec3 ibl = skyR*Fenv*(1.0-rough*0.55) + amb*base*kd*(1.0-rough*0.5);\n"
    "  float ccF = 0.04 + 0.96*pow(1.0-NoV,5.0);\n"
    "  vec3 cc = skyR * uClearcoat * ccF / (1.0 + uClearcoatRough*6.0) * 0.7;\n"
    "  vec3 col = direct + ibl + cc + uEmissive*uEmStrength;\n"
    "  col = col/(col+1.0)*1.5;\n"
    "  col = pow(clamp(col,0.0,1.0), vec3(1.0/2.2));\n"
    "  finalColor = vec4(col, 1.0);\n"
    "}\n";

int main(void)
{
    InitWindow(1280, 720, "BMW M4 2021 - PBR Tramonto Dinamico");
    SetTargetFPS(60);
    DisableCursor();

    Model model = LoadModel("assets/bmw_m4.glb");
    if (model.meshCount == 0) { CloseWindow(); return 1; }

    Shader shader = LoadShaderFromMemory(pbrVS, pbrFS);
    Shader skyShader = LoadShaderFromMemory(skyVS, skyFS);
    if (shader.id == 0 || skyShader.id == 0) { CloseWindow(); return 1; }

    int locBaseCol = GetShaderLocation(shader, "uBaseColor");
    int locMetal   = GetShaderLocation(shader, "uMetallic");
    int locRough   = GetShaderLocation(shader, "uRoughness");
    int locCC      = GetShaderLocation(shader, "uClearcoat");
    int locCCR     = GetShaderLocation(shader, "uClearcoatRough");
    int locEm      = GetShaderLocation(shader, "uEmissive");
    int locEmStr   = GetShaderLocation(shader, "uEmStrength");
    int locCam     = GetShaderLocation(shader, "uCamPos");
    int locSunDir  = GetShaderLocation(shader, "uSunDir");
    int locSunCol  = GetShaderLocation(shader, "uSunColor");
    int locPaint   = GetShaderLocation(shader, "uPaint");
    int locTint    = GetShaderLocation(shader, "uTint");

    for (int i = 0; i < model.materialCount; i++)
        model.materials[i].shader = shader;

    // Bounding box per centrare la camera sull'auto
    BoundingBox box = GetModelBoundingBox(model);
    Vector3 c = { (box.min.x+box.max.x)*0.5f, box.min.y, (box.min.z+box.max.z)*0.5f };

    float yaw = 0.4f, pitch = 0.22f, dist = 7.5f;
    float sunElev = 0.30f, sunAzim = 3.14f;
    Vector3 paint = { PAINT_OPTS[paintIdx].r/255.0f, PAINT_OPTS[paintIdx].g/255.0f, PAINT_OPTS[paintIdx].b/255.0f };

    while (!WindowShouldClose())
    {
        // ---- Input camera orbitale ----
        Vector2 m = GetMouseDelta();
        yaw   -= m.x * 0.003f;
        pitch  = Clamp(pitch + m.y * 0.003f, -0.1f, 1.2f);
        dist   = Clamp(dist - GetMouseWheelMove()*0.8f, 3.0f, 20.0f);
        if (IsKeyPressed(KEY_ONE))   paintIdx = 0;
        if (IsKeyPressed(KEY_TWO))   paintIdx = 1;
        if (IsKeyPressed(KEY_THREE)) paintIdx = 2;
        if (IsKeyPressed(KEY_FOUR))  paintIdx = 3;
        if (IsKeyPressed(KEY_FIVE))  paintIdx = 4;
        paint.x = PAINT_OPTS[paintIdx].r/255.0f;
        paint.y = PAINT_OPTS[paintIdx].g/255.0f;
        paint.z = PAINT_OPTS[paintIdx].b/255.0f;

        // ---- Sole dinamico: cala lentamente, cicla giorno->tramonto->notte ----
        sunElev -= 0.012f * GetFrameTime();
        if (sunElev < -0.30f) sunElev = 0.45f;
        sunAzim += 0.02f * GetFrameTime();
        Vector3 sunDir = { cosf(sunElev)*cosf(sunAzim), sinf(sunElev), cosf(sunElev)*sinf(sunAzim) };
        float warm = 1.0f - Clamp(sunElev/0.30f, 0.0f, 1.0f);
        float dayF = Clamp(sunElev*4.0f + 0.25f, 0.03f, 1.0f);
        Vector3 sunCol = { 1.0f, 0.85f - 0.45f*warm, 0.60f - 0.50f*warm };
        sunCol.x *= dayF; sunCol.y *= dayF; sunCol.z *= dayF;

        // ---- Camera ----
        Vector3 camT = { c.x, c.y + 0.7f, c.z };
        Vector3 camP = { camT.x + dist*cosf(pitch)*sinf(yaw),
                         camT.y + dist*sinf(pitch),
                         camT.z + dist*cosf(pitch)*cosf(yaw) };
        Camera3D cam = { 0 };
        cam.position = camP; cam.target = camT;
        cam.up = (Vector3){0,1,0}; cam.fovy = 45; cam.projection = CAMERA_PERSPECTIVE;
        Vector3 camF = Vector3Normalize(Vector3Subtract(camT, camP));
        Vector3 camR = Vector3Normalize(Vector3CrossProduct(camF, cam.up));
        Vector3 camU = Vector3CrossProduct(camR, camF);

        model.transform = MatrixTranslate(-c.x, -c.y, -c.z);

        BeginDrawing();
            ClearBackground(BLACK);

            // ---- Cielo: fullscreen quad con shader analitico ----
            Vector2 res = { (float)GetScreenWidth(), (float)GetScreenHeight() };
            BeginShaderMode(skyShader);
                SetShaderValue(skyShader, GetShaderLocation(skyShader,"uRes"), &res, SHADER_UNIFORM_VEC2);
                SetShaderValue(skyShader, GetShaderLocation(skyShader,"uCamPos"), &camP, SHADER_UNIFORM_VEC3);
                SetShaderValue(skyShader, GetShaderLocation(skyShader,"uCamF"), &camF, SHADER_UNIFORM_VEC3);
                SetShaderValue(skyShader, GetShaderLocation(skyShader,"uCamR"), &camR, SHADER_UNIFORM_VEC3);
                SetShaderValue(skyShader, GetShaderLocation(skyShader,"uCamU"), &camU, SHADER_UNIFORM_VEC3);
                SetShaderValue(skyShader, GetShaderLocation(skyShader,"uSunDir"), &sunDir, SHADER_UNIFORM_VEC3);
                DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), WHITE);
            EndShaderMode();

            // ---- Auto: PBR per-mesh con parametri reali del GLB ----
            BeginMode3D(cam);
                SetShaderValue(shader, locCam,    &camP,    SHADER_UNIFORM_VEC3);
                SetShaderValue(shader, locSunDir, &sunDir,  SHADER_UNIFORM_VEC3);
                SetShaderValue(shader, locSunCol, &sunCol,  SHADER_UNIFORM_VEC3);
                SetShaderValue(shader, locPaint,  &paint,   SHADER_UNIFORM_VEC3);
                float tintBody = 1.0f, tintOther = 0.0f;
                float alphaCutDummy = 0.0f;
                (void)alphaCutDummy;

                // Pass 1: materiali opachi
                for (int i = 0; i < model.meshCount; i++) {
                    int mi = model.meshMaterial[i];
                    if (mi < 0 || mi >= NMAT_GLB) continue;
                    if (GLBMAT[mi].blend) continue;
                    const GMat *g = &GLBMAT[mi];
                    float bc[4] = { g->baseR, g->baseG, g->baseB, g->baseA };
                    SetShaderValue(shader, locBaseCol, bc, SHADER_UNIFORM_VEC4);
                    SetShaderValue(shader, locMetal, &g->metallic, SHADER_UNIFORM_FLOAT);
                    SetShaderValue(shader, locRough, &g->roughness, SHADER_UNIFORM_FLOAT);
                    SetShaderValue(shader, locCC,    &g->clearcoat, SHADER_UNIFORM_FLOAT);
                    SetShaderValue(shader, locCCR,   &g->clearcoatRough, SHADER_UNIFORM_FLOAT);
                    float em[3] = { g->emR, g->emG, g->emB };
                    SetShaderValue(shader, locEm, em, SHADER_UNIFORM_VEC3);
                    SetShaderValue(shader, locEmStr, &g->emStrength, SHADER_UNIFORM_FLOAT);
                    SetShaderValue(shader, locTint, (mi == 0) ? &tintBody : &tintOther, SHADER_UNIFORM_FLOAT);
                    DrawMesh(model.meshes[i], model.materials[mi], model.transform);
                }
                // Pass 2: materiali trasparenti (vetri)
                for (int i = 0; i < model.meshCount; i++) {
                    int mi = model.meshMaterial[i];
                    if (mi < 0 || mi >= NMAT_GLB || !GLBMAT[mi].blend) continue;
                    const GMat *g = &GLBMAT[mi];
                    float bc[4] = { g->baseR, g->baseG, g->baseB, g->baseA };
                    SetShaderValue(shader, locBaseCol, bc, SHADER_UNIFORM_VEC4);
                    SetShaderValue(shader, locMetal, &g->metallic, SHADER_UNIFORM_FLOAT);
                    SetShaderValue(shader, locRough, &g->roughness, SHADER_UNIFORM_FLOAT);
                    SetShaderValue(shader, locCC,    &g->clearcoat, SHADER_UNIFORM_FLOAT);
                    SetShaderValue(shader, locCCR,   &g->clearcoatRough, SHADER_UNIFORM_FLOAT);
                    float em[3] = { g->emR, g->emG, g->emB };
                    SetShaderValue(shader, locEm, em, SHADER_UNIFORM_VEC3);
                    SetShaderValue(shader, locEmStr, &g->emStrength, SHADER_UNIFORM_FLOAT);
                    SetShaderValue(shader, locTint, &tintOther, SHADER_UNIFORM_FLOAT);
                    DrawMesh(model.meshes[i], model.materials[mi], model.transform);
                }
            EndMode3D();

            DrawText("BMW M4 2021 - Tramonto Dinamico", 10, 10, 20, RAYWHITE);
            DrawText("Mouse: ruota camera | Rotella: zoom | 1-5: vernice", 10, 35, 15, LIGHTGRAY);
            DrawFPS(GetScreenWidth()-90, 10);
        EndDrawing();
    }

    UnloadShader(shader);
    UnloadShader(skyShader);
    UnloadModel(model);
    CloseWindow();
    return 0;
}
