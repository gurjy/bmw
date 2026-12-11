/* =====================================================================
   BMW M4 2021 - PBR + Tramonto Dinamico + Strada + Fisica Auto
   Tutto procedurale GLSL: niente cubemap CPU.
   ===================================================================== */
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "matdata.h"
#include "mattex.h"
#include "version.h"

// Dichiarazione esterna per la funzione di errore Windows (in win32_error.c)
void ShowAssetErrorDialog(const char* assetPath);

typedef enum { CAM_ORBITAL = 0, CAM_FOLLOW = 1, CAM_FREE = 2 } CamMode;

static const Color PAINT_OPTS[5] = {
    { 25,  25,  28, 255 },  // 1: Nero Carbonio
    { 30,  60, 140, 255 },  // 2: Blu Marina Bay (default)
    { 185, 165, 140, 255 }, // 3: Argento Frozen
    { 150,  25,  35, 255 }, // 4: Rosso San Marino
    { 240, 140,  50, 255 }  // 5: Arancio Tramonto
};
static int paintIdx = 1;

/* ---- Sky shader: Rayleigh+Mie + disco sole + stelle (per skybox sphere) ---- */
#define GLSL_SKY \
"vec3 SkyColor(vec3 d, vec3 sd){\n" \
"  float sunDot = max(dot(d, sd), 0.0);\n" \
"  float day = smoothstep(-0.08, 0.18, sd.y);\n" \
"  float warm = 1.0 - smoothstep(0.0, 0.30, sd.y);\n" \
"  float up = max(d.y, 0.0);\n" \
"  vec3 zenith  = mix(vec3(0.008,0.012,0.04), vec3(0.06,0.22,0.65), day);\n" \
"  vec3 horizon = mix(vec3(0.01,0.015,0.03),\n" \
"                     mix(vec3(0.45,0.5,0.6), vec3(1.0,0.5,0.12), warm), day);\n" \
"  float hb = pow(1.0 - up, 2.5);\n" \
"  vec3 col = mix(zenith, horizon, hb);\n" \
"  col += vec3(1.0,0.6,0.2) * pow(sunDot, 8.0) * (0.3 + 3.0*warm) * day;\n" \
"  col += vec3(1.0,0.45,0.12) * pow(sunDot, 3.0) * 0.3 * warm * day;\n" \
"  float disk = smoothstep(0.9995, 0.9999, sunDot);\n" \
"  vec3 sunCol = mix(vec3(1.0,0.9,0.65), vec3(1.0,0.4,0.1), warm);\n" \
"  col += sunCol * disk * 25.0 * day;\n" \
"  col += sunCol * pow(sunDot, 80.0) * 2.0 * day;\n" \
"  return col;\n" \
"}\n"

static const char *skyboxVS =
    "#version 330\n"
    "in vec3 vertexPosition;\n"
    "in vec2 vertexTexCoord;\n"
    "in vec3 vertexNormal;\n"
    "out vec3 worldPos;\n"
    "uniform mat4 mvp;\n"
    "uniform mat4 matModel;\n"
    "void main(){\n"
    "  worldPos = vec3(matModel * vec4(vertexPosition, 1.0));\n"
    "  gl_Position = mvp * vec4(vertexPosition, 1.0);\n"
    "}\n";

static const char *skyboxFS =
    "#version 330\n"
    "in vec3 worldPos;\n"
    "out vec4 finalColor;\n"
    "uniform vec3 uCamPos;\n"
    "uniform vec3 uSunDir;\n"
    GLSL_SKY
    "void main(){\n"
    "  vec3 d = normalize(worldPos - uCamPos);\n"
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
    "uniform float uIsBody;\n"
    "uniform float uIsRoad;\n"
    "uniform vec3 uGroundPos;\n"
    "const float PI = 3.14159265;\n"
    GLSL_SKY
    "float D_GGX(float NoH,float a){ float a2=a*a; float d=(NoH*NoH)*(a2-1.0)+1.0; return a2/(PI*d*d); }\n"
    "float G_Smith(float NoV,float NoL,float k){ return (NoL/(NoL*(1.0-k)+k))*(NoV/(NoV*(1.0-k)+k)); }\n"
    "vec3 F_Schlick(float u,vec3 F0){ return F0 + (1.0-F0)*pow(1.0-u,5.0); }\n"
    "void main(){\n"
    "  vec4 tex = texture(texture0, fragUV);\n"
    "  float hasValidTex = (tex.a > 0.5) ? 1.0 : 0.0;\n"
    "  vec3 base;\n"
    "  // Per carrozzeria: base = vernice selezionata (ignora uBaseColor che può essere 0,0,0 nel GLB)\n"
    "  // Per altri materiali: usa uBaseColor * texture (o fallback bianco)\n"
    "  if (uIsBody > 0.5) {\n"
    "    base = uPaint;\n"
    "  } else {\n"
    "    base = mix(uBaseColor.rgb, tex.rgb * uBaseColor.rgb, hasValidTex);\n"
    "  }\n"
    "  if (uIsRoad > 0.5) {\n"
    "    // Coordinate locali rispetto all'auto (strada segue la vettura).\n"
    "    // gp.x = asse trasversale (lati strada), gp.y = asse longitudinale (dove viaggia)\n"
    "    vec2 gp = fragPosW.xz - uGroundPos.xz;\n"
    "    // micro-rugosità asfalto (più marcata)\n"
    "    float n = sin(gp.x*7.0 + gp.y*3.0) * cos(gp.x*13.0 - gp.y*11.0);\n"
    "    base = base * (0.85 + 0.20 * n);\n"
    "    // linea continua centrale (gialla) - LUNGITUDINALE (parallela a gp.y)\n"
    "    float centerLine = smoothstep(0.06, 0.12, abs(gp.x));\n"
    "    base = mix(base, vec3(0.80, 0.60, 0.10), 1.0 - centerLine);\n"
    "    // spalline bianche laterali - LUNGITUDINALI ai bordi (|gp.x| ~ 3.0)\n"
    "    float shoulder = smoothstep(2.7, 3.0, abs(gp.x));\n"
    "    float edge = 1.0 - smoothstep(3.0, 3.4, abs(gp.x));\n"
    "    base = mix(base, vec3(0.80, 0.80, 0.80), shoulder * edge);\n"
    "  }\n"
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
    "  float roughMod = uIsRoad > 0.5 ? rough * 1.3 : rough;\n"
    "  vec3 amb = SkyColor(N, uSunDir)*0.5 + vec3(uIsRoad > 0.5 ? 0.025 : 0.015);\n"
    "  vec3 ibl = skyR*Fenv*(1.0-roughMod*0.5) + amb*base*kd*(1.0-roughMod*0.4);\n"
    "  float ccF = 0.04 + 0.96*pow(1.0-NoV,5.0);\n"
    "  vec3 cc = vec3(0.0);\n"
    "  if (uIsBody > 0.5 && uClearcoat > 0.5) {\n"
    "    cc = skyR * uClearcoat * ccF / (1.0 + uClearcoatRough*6.0) * 0.7;\n"
    "  }\n"
    "  vec3 col = direct + ibl + cc + uEmissive*uEmStrength;\n"
    "  col = col/(col+1.0)*1.5;\n"
    "  col = pow(clamp(col,0.0,1.0), vec3(1.0/2.2));\n"
    "  finalColor = vec4(col, 1.0);\n"
    "}\n";

/* ---- Mesh piano stradale ---- */
static Model CreateRoadModel(float size, int segments)
{
    Mesh mesh = GenMeshPlane(size, size, segments, segments);
    Model model = LoadModelFromMesh(mesh);
    return model;
}

/* ---- Skybox sphere (grande, centrata sulla camera) ---- */
static Model CreateSkyboxModel(float radius)
{
    Mesh mesh = GenMeshSphere(radius, 64, 64);
    // Inverti normali per vedere l'interno
    for (int i = 0; i < mesh.vertexCount; i++) {
        ((float*)mesh.normals)[i*3+0] *= -1;
        ((float*)mesh.normals)[i*3+1] *= -1;
        ((float*)mesh.normals)[i*3+2] *= -1;
    }
    Model model = LoadModelFromMesh(mesh);
    return model;
}

/* ---- Carrozzeria: clearcoat alto E metallic medio (Material_692/698/279/574) ---- */
static bool IsBodyMaterial(int matIdx)
{
    if (matIdx < 0 || matIdx >= NMAT_GLB) return false;
    return GLBMAT[matIdx].clearcoat > 0.1f && GLBMAT[matIdx].metallic > 0.2f;
}

// ---- Helper: trova percorso assets (accanto all'eseguibile o in CWD) ----
static const char* FindAssetsPath(const char* subpath) {
    static char full[512];
    // 1. Prova accanto all'eseguibile
    const char* exePath = GetApplicationDirectory();
    if (exePath) {
        snprintf(full, sizeof(full), "%s/%s", exePath, subpath);
        if (FileExists(full)) return full;
    }
    // 2. Prova CWD
    snprintf(full, sizeof(full), "%s", subpath);
    if (FileExists(full)) return full;
    // 3. Fallback
    return subpath;
}

int main(int argc, char** argv)
{
    // ---- Modalita' diagnostica: scenario fedele (tap WASD + TAB tra le 3 camere) ----
    bool diagMode = (argc > 1) && (strstr(argv[1], "diag") != 0);
    FILE* diagLog = diagMode ? fopen("diag.log", "w") : NULL;
    int diagFrame = 0;
    bool vkW = false, vkS = false, vkA = false, vkD = false, vkBrk = false, vkTab = false;

    // Messaggio versione all'avvio
    printf("========================================\n");
    printf("%s v%s\n", PROJECT_NAME, PROJECT_VERSION);
    printf("Build: %s\n", BUILD_DATE);
    printf("========================================\n");
    printf("Controllo asset...\n");

    InitWindow(1280, 720, "BMW M4 2021 - PBR Tramonto + Strada");
    SetTargetFPS(60);
    DisableCursor();

    const char* modelPath = FindAssetsPath("assets/bmw_m4.glb");
    Model model = LoadModel(modelPath);
    if (model.meshCount == 0) {
        TraceLog(LOG_ERROR, "Modello non trovato: %s", modelPath);
        TraceLog(LOG_ERROR, "Assicurati che la cartella 'assets/' sia accanto all'eseguibile.");
        ShowAssetErrorDialog(modelPath);
        CloseWindow();
        return 1;
    }

    /* ---- Carica 18 texture da assets/textures/ ---- */
    Texture2D textures[18];
    for (int i = 0; i < 18; i++) {
        char relPath[128];
        sprintf(relPath, "assets/textures/image_%d.png", i);
        const char* fullPath = FindAssetsPath(relPath);
        textures[i] = LoadTexture(fullPath);
        if (textures[i].id == 0) {
            TraceLog(LOG_WARNING, "Texture non trovata: %s (cercato: %s)", relPath, fullPath);
        } else {
            SetTextureFilter(textures[i], TEXTURE_FILTER_TRILINEAR);
            GenTextureMipmaps(&textures[i]);
        }
    }

    Shader shader = LoadShaderFromMemory(pbrVS, pbrFS);
    Shader skyShader = LoadShaderFromMemory(skyboxVS, skyboxFS);
    if (shader.id == 0 || skyShader.id == 0) { CloseWindow(); return 1; }

    // Creamo una texture bianca di fallback per materiali senza texture
    unsigned char whiteData[4] = { 255, 255, 255, 255 };
    Image whiteImg = { whiteData, 1, 1, 1, 8 };
    Texture2D whiteTex = LoadTextureFromImage(whiteImg);

    // Uniform locations PBR
    int locBaseCol  = GetShaderLocation(shader, "uBaseColor");
    int locMetal    = GetShaderLocation(shader, "uMetallic");
    int locRough    = GetShaderLocation(shader, "uRoughness");
    int locCC       = GetShaderLocation(shader, "uClearcoat");
    int locCCR      = GetShaderLocation(shader, "uClearcoatRough");
    int locEm       = GetShaderLocation(shader, "uEmissive");
    int locEmStr    = GetShaderLocation(shader, "uEmStrength");
    int locCam      = GetShaderLocation(shader, "uCamPos");
    int locSunDir   = GetShaderLocation(shader, "uSunDir");
    int locSunCol   = GetShaderLocation(shader, "uSunColor");
    int locPaint    = GetShaderLocation(shader, "uPaint");
    int locIsBody   = GetShaderLocation(shader, "uIsBody");
    int locIsRoad   = GetShaderLocation(shader, "uIsRoad");

    // Uniform locations Skybox
    int locSkyCam   = GetShaderLocation(skyShader, "uCamPos");
    int locSkySun   = GetShaderLocation(skyShader, "uSunDir");

    for (int i = 0; i < model.materialCount; i++)
        model.materials[i].shader = shader;

    // Road model - leggermente sotto Y=0 per evitare Z-fighting
    Model road = CreateRoadModel(400.0f, 80);
    road.materials[0].shader = shader;  // USA PBR SHADER PER STRADA

    // Skybox sphere (grande, segue la camera)
    Model skybox = CreateSkyboxModel(500.0f);
    skybox.materials[0].shader = skyShader;

    // Bounding box auto
    BoundingBox box = GetModelBoundingBox(model);
    // Y: uso min (bassa) così le ruote toccano y=0; X/Z: centro
    Vector3 modelCenter = { (box.min.x+box.max.x)*0.5f, box.min.y, (box.min.z+box.max.z)*0.5f };

    // ---- Stato auto ----
    Vector3 carPos = { 0, 0, 0 };
    float carYaw = 0.0f;
    float carSpeed = 0.0f;
    const float MAX_SPEED = 35.0f;
    const float ACCEL = 12.0f;
    const float BRAKE = 20.0f;
    const float DRAG_COEFF = 0.32;
    const float ROLL_RESIST = 0.015f;
    const float TURN_SPEED = 2.8f;
    const float WHEELBASE = 2.85f;
    bool handbrake = false;

    // ---- Camera ----
    CamMode camMode = CAM_FOLLOW;
    float orbitalYaw = 0.4f, orbitalPitch = 0.22f, orbitalDist = 10.0f;
    float freeYaw = 0.0f, freePitch = 0.0f;
    Vector3 freePos = { 0, 5, 20 };
    float followDist = 9.0f, followHeight = 2.2f;
    Vector3 followCamPos = {0,0,0};
    bool followCamInitialized = false;
    int lastCamMode = -1;

    // ---- Sole ----
    // Parte a tramonto basso (0.06 rad ~ 3.5 deg) così all'avvio si vede il cielo caldo
    // e il disco sole, NON il cielo azzurro di mezzogiorno.
    float sunElev = 0.06f, sunAzim = 1.85f;   // sole davanti alla camera in FOLLOW: tramonto in visuale
    Vector3 paintCol = { PAINT_OPTS[paintIdx].r/255.0f, PAINT_OPTS[paintIdx].g/255.0f, PAINT_OPTS[paintIdx].b/255.0f };

    while (!WindowShouldClose())
    {
        float dt = GetFrameTime();
        // Spike dt: il primo frame (e i primi ~3, warm-up GPU) puo' durare
        // secondi -> senza clamp l'auto teletratta, la speed salta e la
        // camera spara. Limite 1/30 s.
        if (dt > 1.0f/30.0f) dt = 1.0f/30.0f;

        // ===== INPUT =====
        if (IsKeyPressed(KEY_TAB) || (diagMode && vkTab)) {
            camMode = (camMode + 1) % 3;
            if (diagLog) fprintf(diagLog, "TAB f=%d -> camMode=%d\n", diagFrame, camMode);
        }

        // Reset follow camera SOLO quando si ENTRA in FOLLOW mode
        if (camMode == CAM_FOLLOW && lastCamMode != CAM_FOLLOW) {
            followCamInitialized = false;
        }
        lastCamMode = camMode;

        if (IsKeyPressed(KEY_ONE))   paintIdx = 0;
        if (IsKeyPressed(KEY_TWO))   paintIdx = 1;
        if (IsKeyPressed(KEY_THREE)) paintIdx = 2;
        if (IsKeyPressed(KEY_FOUR))  paintIdx = 3;
        if (IsKeyPressed(KEY_FIVE))  paintIdx = 4;
        paintCol.x = PAINT_OPTS[paintIdx].r/255.0f;
        paintCol.y = PAINT_OPTS[paintIdx].g/255.0f;
        paintCol.z = PAINT_OPTS[paintIdx].b/255.0f;

        bool accel = IsKeyDown(KEY_W) || IsKeyDown(KEY_UP);
        bool brake = IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN);
        bool turnLeft  = IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT);
        bool turnRight = IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT);
        handbrake = IsKeyDown(KEY_SPACE);

        // DIAG: tap virtuali (W per 2 frame, poi S, A, D, TAB su ogni camera)
        if (diagMode) {
            if      (diagFrame ==  30) vkW   = true;
            else if (diagFrame ==  32) { vkW = false; vkS   = true; }
            else if (diagFrame ==  34) { vkS = false; vkA   = true; }
            else if (diagFrame ==  36) { vkA = false; vkD   = true; }
            else if (diagFrame ==  40) vkD = false;
            else if (diagFrame ==  60) vkTab = true;
            else if (diagFrame ==  65) { vkTab = false; vkW = true; }      // ora in ORBITAL
            else if (diagFrame ==  67) { vkW = false; vkS   = true; }
            else if (diagFrame ==  70) vkS = false;
            else if (diagFrame ==  90) vkTab = true;
            else if (diagFrame ==  95) { vkTab = false; vkW = true; }      // ora in FREE: WASD = fly camera
            else if (diagFrame == 100) { vkW = false; vkS = true; vkA = true; vkD = true; }
            else if (diagFrame == 104) { vkS = vkA = vkD = false; vkTab = true; }
            else if (diagFrame == 110) vkTab = false;                      // di nuovo in FOLLOW
            accel = accel || vkW;  brake = brake || vkS;
            turnLeft = turnLeft || vkA;  turnRight = turnRight || vkD;
            handbrake = handbrake || vkBrk;
        }

        // Fisica
        float engineForce = 0.0f;
        if (accel) engineForce = ACCEL * (carSpeed >= 0 ? 1.0f : 2.0f);
        if (brake) engineForce = -BRAKE * (carSpeed > 0 ? 1.0f : -1.0f);

        float dragForce = -(DRAG_COEFF * carSpeed * fabsf(carSpeed) + ROLL_RESIST * carSpeed);
        if (handbrake && fabsf(carSpeed) > 0.5f) dragForce -= 15.0f * (carSpeed > 0 ? 1.0f : -1.0f);

        carSpeed += (engineForce + dragForce) * dt;
        carSpeed = Clamp(carSpeed, -MAX_SPEED*0.4f, MAX_SPEED);

        float steerAngle = 0.0f;
        float speedRatio = Clamp(fabsf(carSpeed) / MAX_SPEED, 0.0f, 1.0f);
        if (turnLeft)  steerAngle =  TURN_SPEED * dt * speedRatio;
        if (turnRight) steerAngle = -TURN_SPEED * dt * speedRatio;
        if (handbrake) steerAngle *= 1.5f;

        if (fabsf(carSpeed) > 0.01f) {
            float angularVel = carSpeed * tanf(steerAngle) / WHEELBASE;
            carYaw += angularVel;
        }

        Vector3 forward = { sinf(carYaw), 0, cosf(carYaw) };
        carPos.x += forward.x * carSpeed * dt;
        carPos.z += forward.z * carSpeed * dt;

        // ===== SOLE: ciclo lento (giorno -> tramonto), mai buio totale =====
        sunElev -= 0.0022f * dt;      // ~7 min da giorno a alba bassa, poi riciclo
        if (sunElev < -0.06f) sunElev = 0.50f;   // salta il buio notturno
        sunAzim += 0.008f * dt;
        Vector3 sunDir = { cosf(sunElev)*cosf(sunAzim), sinf(sunElev), cosf(sunElev)*sinf(sunAzim) };
        float warm = 1.0f - Clamp(sunElev/0.30f, 0.0f, 1.0f);
        float dayF = Clamp(sunElev*4.0f + 0.45f, 0.25f, 1.0f);  // fondo più alto: niente nero
        Vector3 sunCol = { 1.0f, 0.85f - 0.45f*warm, 0.60f - 0.50f*warm };
        sunCol.x *= dayF; sunCol.y *= dayF; sunCol.z *= dayF;

        // ===== CAMERA =====
        Camera3D cam = { 0 };
        cam.fovy = 45; cam.projection = CAMERA_PERSPECTIVE;
        Vector3 camF, camR, camU;

        switch (camMode) {
            case CAM_ORBITAL: {
                Vector2 m = GetMouseDelta();
                orbitalYaw   -= m.x * 0.003f;
                orbitalPitch  = Clamp(orbitalPitch + m.y * 0.003f, -0.1f, 1.2f);
                orbitalDist   = Clamp(orbitalDist - GetMouseWheelMove()*0.8f, 4.0f, 40.0f);
                Vector3 target = { carPos.x, carPos.y + 0.8f, carPos.z };
                cam.target = target;
                cam.position = (Vector3){
                    target.x + orbitalDist*cosf(orbitalPitch)*sinf(orbitalYaw),
                    target.y + orbitalDist*sinf(orbitalPitch),
                    target.z + orbitalDist*cosf(orbitalPitch)*cosf(orbitalYaw)
                };
                cam.up = (Vector3){0,1,0};
            } break;

            case CAM_FOLLOW: {
                Vector3 target = { carPos.x, carPos.y + 0.8f, carPos.z };
                Vector3 desiredPos = {
                    target.x - sinf(carYaw) * followDist,
                    target.y + followHeight,
                    target.z - cosf(carYaw) * followDist
                };
                if (!followCamInitialized) {
                    followCamPos = desiredPos;
                    followCamInitialized = true;
                }
                followCamPos = Vector3Lerp(followCamPos, desiredPos, 1.0f - powf(0.94f, 60.0f * dt));
                cam.position = followCamPos;
                cam.target = target;
                cam.up = (Vector3){0,1,0};
                followDist = Clamp(followDist - GetMouseWheelMove()*0.5f, 5.0f, 25.0f);
            } break;

            case CAM_FREE: {
                Vector2 m = GetMouseDelta();
                freeYaw   -= m.x * 0.003f;
                freePitch  = Clamp(freePitch + m.y * 0.003f, -1.5f, 1.5f);
                float moveSpeed = 20.0f * dt;
                if (IsKeyDown(KEY_LEFT_SHIFT)) moveSpeed *= 4.0f;
                Vector3 fwd = { cosf(freePitch)*sinf(freeYaw), sinf(freePitch), cosf(freePitch)*cosf(freeYaw) };
                Vector3 rgt = { cosf(freeYaw), 0, -sinf(freeYaw) };
                if (IsKeyDown(KEY_W)) freePos = Vector3Add(freePos, Vector3Scale(fwd, moveSpeed));
                if (IsKeyDown(KEY_S)) freePos = Vector3Subtract(freePos, Vector3Scale(fwd, moveSpeed));
                if (IsKeyDown(KEY_D)) freePos = Vector3Add(freePos, Vector3Scale(rgt, moveSpeed));
                if (IsKeyDown(KEY_A)) freePos = Vector3Subtract(freePos, Vector3Scale(rgt, moveSpeed));
                if (IsKeyDown(KEY_Q)) freePos.y += moveSpeed;
                if (IsKeyDown(KEY_E)) freePos.y -= moveSpeed;
                cam.position = freePos;
                cam.target = Vector3Add(freePos, fwd);
                cam.up = (Vector3){0,1,0};
                cam.fovy = Clamp(cam.fovy - GetMouseWheelMove()*2.0f, 20.0f, 90.0f);
            } break;
        }

        camF = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
        camR = Vector3Normalize(Vector3CrossProduct(camF, cam.up));
        camU = Vector3CrossProduct(camR, camF);

        // ===== MODEL TRANSFORM =====
        // Ordine corretto: trasla al centro -> ruota -> trasla a posizione mondo
        // In row-major (raylib): M = translateCar * rotateCar * translateCenter
        Matrix translateCenter = MatrixTranslate(-modelCenter.x, -modelCenter.y, -modelCenter.z);
        Matrix rotateCar = MatrixRotateY(carYaw);
        Matrix translateCar = MatrixTranslate(carPos.x, carPos.y, carPos.z);
        Matrix tmp = MatrixMultiply(rotateCar, translateCenter);
        model.transform = MatrixMultiply(translateCar, tmp);

        // Skybox segue la camera (centrato su cam.position)
        skybox.transform = MatrixTranslate(cam.position.x, cam.position.y, cam.position.z);

        // ===== RENDER =====
        BeginDrawing();
            ClearBackground(BLACK);

            // ---- Scena 3D ----
            BeginMode3D(cam);

                // 1. SKYBOX (disegnata PRIMA, depth mask OFF per stare dietro a tutto)
                // Skybox sphere con normali invertite: serve cullare le front face (esterno sfera)
                rlDisableDepthMask();
                rlSetCullFace(RL_CULL_FACE_FRONT);
                BeginShaderMode(skyShader);
                    SetShaderValue(skyShader, locSkyCam, &cam.position, SHADER_UNIFORM_VEC3);
                    SetShaderValue(skyShader, locSkySun, &sunDir, SHADER_UNIFORM_VEC3);
                    DrawModel(skybox, (Vector3){0,0,0}, 1.0f, WHITE);
                EndShaderMode();
                rlSetCullFace(RL_CULL_FACE_BACK);
                rlEnableDepthMask();

                // 2. STRADA + AUTO
                SetShaderValue(shader, locCam,    &cam.position, SHADER_UNIFORM_VEC3);
                SetShaderValue(shader, locSunDir, &sunDir,       SHADER_UNIFORM_VEC3);
                SetShaderValue(shader, locSunCol, &sunCol,       SHADER_UNIFORM_VEC3);
                SetShaderValue(shader, locPaint,  &paintCol,     SHADER_UNIFORM_VEC3);

                // ---- Strada (segue l'auto su X/Z, Y=-0.05) ----
                float one = 1.0f, zero = 0.0f;
                int locGround = GetShaderLocation(shader, "uGroundPos");
                SetShaderValue(shader, locIsRoad, &one, SHADER_UNIFORM_FLOAT);
                SetShaderValue(shader, locIsBody, &zero, SHADER_UNIFORM_FLOAT);
                SetShaderValue(shader, locGround, &carPos, SHADER_UNIFORM_VEC3);
                float roadBase[4] = { 0.22f, 0.20f, 0.18f, 1.0f };  // asfalto caldo (giallogiallo, non bluastro)
                float roadMetal = 0.0f, roadRough = 0.9f, roadCC = 0.0f, roadCCR = 0.0f;
                float roadEm[3] = { 0,0,0 }; float roadEmStr = 1.0f;
                SetShaderValue(shader, locBaseCol, roadBase, SHADER_UNIFORM_VEC4);
                SetShaderValue(shader, locMetal, &roadMetal, SHADER_UNIFORM_FLOAT);
                SetShaderValue(shader, locRough, &roadRough, SHADER_UNIFORM_FLOAT);
                SetShaderValue(shader, locCC, &roadCC, SHADER_UNIFORM_FLOAT);
                SetShaderValue(shader, locCCR, &roadCCR, SHADER_UNIFORM_FLOAT);
                SetShaderValue(shader, locEm, roadEm, SHADER_UNIFORM_VEC3);
                SetShaderValue(shader, locEmStr, &roadEmStr, SHADER_UNIFORM_FLOAT);
                // La strada usa la texture bianca di fallback
                SetShaderValueTexture(shader, GetShaderLocation(shader, "texture0"), whiteTex);
                DrawModel(road, (Vector3){carPos.x, -0.05f, carPos.z}, 1.0f, WHITE);

                // ---- Auto ----
                SetShaderValue(shader, locIsRoad, &zero, SHADER_UNIFORM_FLOAT);
                // Pass 1: opachi
                for (int i = 0; i < model.meshCount; i++) {
                    int mi = model.meshMaterial[i];
                    if (mi < 0 || mi >= NMAT_GLB) continue;
                    const GMat *g = &GLBMAT[mi];
                    if (g->blend) continue; // salta vetri

                    bool isBody = IsBodyMaterial(mi);
                    SetShaderValue(shader, locIsBody, isBody ? &one : &zero, SHADER_UNIFORM_FLOAT);

                    float bc[4] = { g->baseR, g->baseG, g->baseB, g->baseA };
                    SetShaderValue(shader, locBaseCol, bc, SHADER_UNIFORM_VEC4);
                    SetShaderValue(shader, locMetal, &g->metallic, SHADER_UNIFORM_FLOAT);
                    SetShaderValue(shader, locRough, &g->roughness, SHADER_UNIFORM_FLOAT);
                    SetShaderValue(shader, locCC,    &g->clearcoat, SHADER_UNIFORM_FLOAT);
                    SetShaderValue(shader, locCCR,   &g->clearcoatRough, SHADER_UNIFORM_FLOAT);
                    float em[3] = { g->emR, g->emG, g->emB };
                    SetShaderValue(shader, locEm, em, SHADER_UNIFORM_VEC3);
                    SetShaderValue(shader, locEmStr, &g->emStrength, SHADER_UNIFORM_FLOAT);

                    // Bind texture: usa texture albedo se presente, altrimenti bianca (1,1,1)
                    int texIdx = GTEX[mi].texAlbedo;
                    int texLoc = GetShaderLocation(shader, "texture0");
                    if (texIdx >= 0 && texIdx < 18 && textures[texIdx].id > 0) {
                        SetShaderValueTexture(shader, texLoc, textures[texIdx]);
                    } else {
                        SetShaderValueTexture(shader, texLoc, whiteTex);
                    }

                    DrawMesh(model.meshes[i], model.materials[mi], model.transform);
                }
                // Pass 2: vetri (trasparenti) - abilita blending
                rlSetBlendMode(BLEND_ALPHA);
                rlDisableDepthMask();  // depth write OFF per trasparenze (solo read)
                for (int i = 0; i < model.meshCount; i++) {
                    int mi = model.meshMaterial[i];
                    if (mi < 0 || mi >= NMAT_GLB || !GLBMAT[mi].blend) continue;
                    const GMat *g = &GLBMAT[mi];
                    SetShaderValue(shader, locIsBody, &zero, SHADER_UNIFORM_FLOAT);

                    float bc[4] = { g->baseR, g->baseG, g->baseB, g->baseA };
                    SetShaderValue(shader, locBaseCol, bc, SHADER_UNIFORM_VEC4);
                    SetShaderValue(shader, locMetal, &g->metallic, SHADER_UNIFORM_FLOAT);
                    SetShaderValue(shader, locRough, &g->roughness, SHADER_UNIFORM_FLOAT);
                    SetShaderValue(shader, locCC,    &g->clearcoat, SHADER_UNIFORM_FLOAT);
                    SetShaderValue(shader, locCCR,   &g->clearcoatRough, SHADER_UNIFORM_FLOAT);
                    float em[3] = { g->emR, g->emG, g->emB };
                    SetShaderValue(shader, locEm, em, SHADER_UNIFORM_VEC3);
                    SetShaderValue(shader, locEmStr, &g->emStrength, SHADER_UNIFORM_FLOAT);

                    int texIdx = GTEX[mi].texAlbedo;
                    int texLoc = GetShaderLocation(shader, "texture0");
                    if (texIdx >= 0 && texIdx < 18 && textures[texIdx].id > 0) {
                        SetShaderValueTexture(shader, texLoc, textures[texIdx]);
                    } else {
                        SetShaderValueTexture(shader, texLoc, whiteTex);
                    }

                    DrawMesh(model.meshes[i], model.materials[mi], model.transform);
                }
                rlSetBlendMode(BLEND_ALPHA);  // ripristina default
                rlEnableDepthMask();          // riabilita depth write per prossimi frame

            EndMode3D();

            // ---- HUD (testo NERO su sfondo semi-trasparente chiaro) ----
            const char* modeStr[] = { "ORBITAL", "FOLLOW", "FREE FLY" };
            int hudX = 10, hudY = 10, lineH = 22;
            // Sfondo HUD chiaro per testo nero
            DrawRectangle(hudX-5, hudY-5, 440, 110, (Color){255,255,255,200});
            DrawText("BMW M4 2021 - PBR Tramonto + Strada", hudX, hudY, 20, BLACK); hudY += lineH;
            DrawText(TextFormat("Camera: %s  [TAB]", modeStr[camMode]), hudX, hudY, 15, BLACK); hudY += lineH;
            DrawText("W/S accel/brake  A/D sterza  SPAZIO freno a mano  1-5: vernice", hudX, hudY, 15, BLACK); hudY += lineH;
            DrawText(TextFormat("Vel: %.0f km/h  Pos: %.0f, %.0f, %.0f  Yaw: %.0f deg", fabsf(carSpeed)*3.6f, carPos.x, carPos.y, carPos.z, carYaw*RAD2DEG), hudX, hudY, 15, BLACK); hudY += lineH;
            DrawText(TextFormat("Vernice: %d  Sole: %.1f deg", paintIdx+1, sunElev*RAD2DEG), hudX, hudY, 15, BLACK);
            DrawFPS(GetScreenWidth()-90, 10);
        EndDrawing();

        // ---- DIAG: log stato + screenshot + sample pixel + errori GL ----
        if (diagMode) {
            diagFrame++;
            // Load screen image per sample pixel
            Image scr = LoadImageFromScreen();
            Color cC  = (scr.data) ? GetImageColor(scr, 640, 360) : (Color){0,0,0,255};
            Color cTL = (scr.data) ? GetImageColor(scr, 640, 80)   : (Color){0,0,0,255};
            Color cBL = (scr.data) ? GetImageColor(scr, 100, 600)  : (Color){0,0,0,255};
            if (scr.data) UnloadImage(scr);
            float nans = (isnan(carPos.x)||isnan(carPos.y)||isnan(carPos.z)||
                          isnan(cam.position.x)||isnan(cam.position.y)||isnan(cam.position.z)||
                          isnan(carSpeed)||isnan(carYaw)) ? 1.0f : 0.0f;
            if (diagLog) {
                fprintf(diagLog, "f=%d camMode=%d cam=(%.2f,%.2f,%.2f) car=(%.2f,%.2f,%.2f) spd=%.2f yaw=%.2f sunElev=%.3f sunAzim=%.3f dayF=%.3f NaN=%s "
                        "pxCenter=%02X%02X%02X pxSky=%02X%02X%02X pxGround=%02X%02X%02X\n",
                        diagFrame, camMode,
                        cam.position.x, cam.position.y, cam.position.z,
                        carPos.x, carPos.y, carPos.z, carSpeed, carYaw, sunElev, sunAzim, dayF, nans? "YES":"no",
                        cC.r, cC.g, cC.b, cTL.r, cTL.g, cTL.b, cBL.r, cBL.g, cBL.b);
            }
            // Screenshot a intervalli + frame chiave (primo, dopo 1s, 3s, 6s, 12s)
            if (diagFrame == 1 || diagFrame % 60 == 0 || diagFrame == 719) {
                char shot[64];
                snprintf(shot, sizeof(shot), "diag_frame_%04d.png", diagFrame);
                TakeScreenshot(shot);
                if (diagLog) fprintf(diagLog, "SHOT %s\n", shot);
            }
            if (diagFrame >= 480) break;  // 8 secondi di guida automatica (W 300 + curve 180)
        }
    }

    for (int i = 0; i < 18; i++) if (textures[i].id) UnloadTexture(textures[i]);
    UnloadShader(shader);
    UnloadShader(skyShader);
    UnloadModel(model);
    UnloadModel(road);
    UnloadModel(skybox);
    CloseWindow();
    return 0;
}