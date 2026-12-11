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

typedef enum { CAM_ORBITAL = 0, CAM_FOLLOW = 1, CAM_FREE = 2 } CamMode;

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

    // Bounding box per centrare l'auto
    BoundingBox box = GetModelBoundingBox(model);
    Vector3 modelCenter = { (box.min.x+box.max.x)*0.5f, box.min.y, (box.min.z+box.max.z)*0.5f };

    // ---- Stato auto ----
    Vector3 carPos = { 0, 0, 0 };
    float carYaw = 0.0f;           // rotazione Y auto (radianti)
    float carSpeed = 0.0f;         // velocità attuale
    const float MAX_SPEED = 25.0f; // unità/secondo
    const float ACCEL = 18.0f;
    const float BRAKE = 30.0f;
    const float DRAG = 2.0f;
    const float TURN_SPEED = 2.5f; // rad/s a velocità max

    // ---- Stato camera ----
    CamMode camMode = CAM_ORBITAL;
    float orbitalYaw = 0.4f, orbitalPitch = 0.22f, orbitalDist = 7.5f;
    float freeYaw = 0.0f, freePitch = 0.0f;
    Vector3 freePos = { 0, 2, 10 };
    float followDist = 8.0f, followHeight = 2.5f, followLerp = 0.08f;

    // ---- Sole ----
    float sunElev = 0.30f, sunAzim = 3.14f;
    Vector3 paintCol = { PAINT_OPTS[paintIdx].r/255.0f, PAINT_OPTS[paintIdx].g/255.0f, PAINT_OPTS[paintIdx].b/255.0f };

    while (!WindowShouldClose())
    {
        float dt = GetFrameTime();

        // ===== INPUT =====
        // Camera mode toggle: TAB
        if (IsKeyPressed(KEY_TAB)) {
            camMode = (camMode + 1) % 3;
        }

        // Paint colors 1-5
        if (IsKeyPressed(KEY_ONE))   paintIdx = 0;
        if (IsKeyPressed(KEY_TWO))   paintIdx = 1;
        if (IsKeyPressed(KEY_THREE)) paintIdx = 2;
        if (IsKeyPressed(KEY_FOUR))  paintIdx = 3;
        if (IsKeyPressed(KEY_FIVE))  paintIdx = 4;
        paintCol.x = PAINT_OPTS[paintIdx].r/255.0f;
        paintCol.y = PAINT_OPTS[paintIdx].g/255.0f;
        paintCol.z = PAINT_OPTS[paintIdx].b/255.0f;

        // Car movement (WASD / frecce) - funziona in tutte le modalità camera
        bool accel = IsKeyDown(KEY_W) || IsKeyDown(KEY_UP);
        bool brake = IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN);
        bool turnLeft  = IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT);
        bool turnRight = IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT);

        if (accel)  carSpeed += ACCEL * dt;
        if (brake)  carSpeed -= BRAKE * dt;
        carSpeed -= carSpeed * DRAG * dt; // attrito
        carSpeed = Clamp(carSpeed, -MAX_SPEED*0.3f, MAX_SPEED);

        // Sterzata proporzionale alla velocità
        float turnAmount = TURN_SPEED * dt * Clamp(fabsf(carSpeed) / MAX_SPEED, 0.2f, 1.0f);
        if (turnLeft && carSpeed > 0.1f)  carYaw += turnAmount;
        if (turnRight && carSpeed > 0.1f) carYaw -= turnAmount;
        if (turnLeft && carSpeed < -0.1f) carYaw -= turnAmount; // retromarcia inversa
        if (turnRight && carSpeed < -0.1f) carYaw += turnAmount;

        // Avanti nella direzione dell'auto
        Vector3 forward = { sinf(carYaw), 0, cosf(carYaw) };
        carPos.x += forward.x * carSpeed * dt;
        carPos.z += forward.z * carSpeed * dt;

        // ===== SOLE DINAMICO =====
        sunElev -= 0.012f * dt;
        if (sunElev < -0.30f) sunElev = 0.45f;
        sunAzim += 0.02f * dt;
        Vector3 sunDir = { cosf(sunElev)*cosf(sunAzim), sinf(sunElev), cosf(sunElev)*sinf(sunAzim) };
        float warm = 1.0f - Clamp(sunElev/0.30f, 0.0f, 1.0f);
        float dayF = Clamp(sunElev*4.0f + 0.25f, 0.03f, 1.0f);
        Vector3 sunCol = { 1.0f, 0.85f - 0.45f*warm, 0.60f - 0.50f*warm };
        sunCol.x *= dayF; sunCol.y *= dayF; sunCol.z *= dayF;

        // ===== CAMERA per modalità =====
        Camera3D cam = { 0 };
        cam.fovy = 45; cam.projection = CAMERA_PERSPECTIVE;
        Vector3 camF, camR, camU;

        switch (camMode) {
            case CAM_ORBITAL: {
                // Orbital: mouse orbita, rotella zoom
                Vector2 m = GetMouseDelta();
                orbitalYaw   -= m.x * 0.003f;
                orbitalPitch  = Clamp(orbitalPitch + m.y * 0.003f, -0.1f, 1.2f);
                orbitalDist   = Clamp(orbitalDist - GetMouseWheelMove()*0.8f, 3.0f, 30.0f);
                Vector3 target = { carPos.x, carPos.y + 0.7f, carPos.z };
                cam.target = target;
                cam.position = (Vector3){
                    target.x + orbitalDist*cosf(orbitalPitch)*sinf(orbitalYaw),
                    target.y + orbitalDist*sinf(orbitalPitch),
                    target.z + orbitalDist*cosf(orbitalPitch)*cosf(orbitalYaw)
                };
                cam.up = (Vector3){0,1,0};
            } break;

            case CAM_FOLLOW: {
                // Follow: camera dietro l'auto, smussata
                Vector3 target = { carPos.x, carPos.y + 0.7f, carPos.z };
                Vector3 desiredPos = {
                    target.x - sinf(carYaw) * followDist,
                    target.y + followHeight,
                    target.z - cosf(carYaw) * followDist
                };
                // Lerp posizione camera per smooth follow
                static Vector3 followCamPos = {0,0,0};
                if (followCamPos.x == 0 && followCamPos.y == 0 && followCamPos.z == 0)
                    followCamPos = desiredPos;
                followCamPos = Vector3Lerp(followCamPos, desiredPos, followLerp * 60.0f * dt);
                cam.position = followCamPos;
                cam.target = target;
                cam.up = (Vector3){0,1,0};
                // Scroll wheel cambia distanza follow
                followDist = Clamp(followDist - GetMouseWheelMove()*0.5f, 4.0f, 20.0f);
            } break;

            case CAM_FREE: {
                // Free fly: WASD muove camera, mouse ruota, Q/E su/giù
                Vector2 m = GetMouseDelta();
                freeYaw   -= m.x * 0.003f;
                freePitch  = Clamp(freePitch + m.y * 0.003f, -1.5f, 1.5f);
                float moveSpeed = 15.0f * dt;
                if (IsKeyDown(KEY_LEFT_SHIFT)) moveSpeed *= 3.0f;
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
                // Scroll wheel FOV
                cam.fovy = Clamp(cam.fovy - GetMouseWheelMove()*2.0f, 20.0f, 90.0f);
            } break;
        }

        camF = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
        camR = Vector3Normalize(Vector3CrossProduct(camF, cam.up));
        camU = Vector3CrossProduct(camR, camF);

        // ===== MODEL TRANSFORM: centra + ruota + posiziona auto =====
        Matrix translateCenter = MatrixTranslate(-modelCenter.x, -modelCenter.y, -modelCenter.z);
        Matrix rotateCar = MatrixRotateY(carYaw);
        Matrix translateCar = MatrixTranslate(carPos.x, carPos.y, carPos.z);
        model.transform = MatrixMultiply(MatrixMultiply(translateCenter, rotateCar), translateCar);

        // ===== RENDER =====
        BeginDrawing();
            ClearBackground(BLACK);

            // ---- Cielo: fullscreen quad ----
            Vector2 res = { (float)GetScreenWidth(), (float)GetScreenHeight() };
            BeginShaderMode(skyShader);
                SetShaderValue(skyShader, GetShaderLocation(skyShader,"uRes"), &res, SHADER_UNIFORM_VEC2);
                SetShaderValue(skyShader, GetShaderLocation(skyShader,"uCamPos"), &cam.position, SHADER_UNIFORM_VEC3);
                SetShaderValue(skyShader, GetShaderLocation(skyShader,"uCamF"), &camF, SHADER_UNIFORM_VEC3);
                SetShaderValue(skyShader, GetShaderLocation(skyShader,"uCamR"), &camR, SHADER_UNIFORM_VEC3);
                SetShaderValue(skyShader, GetShaderLocation(skyShader,"uCamU"), &camU, SHADER_UNIFORM_VEC3);
                SetShaderValue(skyShader, GetShaderLocation(skyShader,"uSunDir"), &sunDir, SHADER_UNIFORM_VEC3);
                DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), WHITE);
            EndShaderMode();

            // ---- Auto: PBR per-mesh ----
            BeginMode3D(cam);
                SetShaderValue(shader, locCam,    &cam.position, SHADER_UNIFORM_VEC3);
                SetShaderValue(shader, locSunDir, &sunDir,       SHADER_UNIFORM_VEC3);
                SetShaderValue(shader, locSunCol, &sunCol,       SHADER_UNIFORM_VEC3);
                SetShaderValue(shader, locPaint,  &paintCol,     SHADER_UNIFORM_VEC3);
                float tintBody = 1.0f, tintOther = 0.0f;

                // Pass 1: opachi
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
                // Pass 2: trasparenti (vetri)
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

            // ---- HUD ----
            DrawText("BMW M4 2021 - PBR Tramonto Dinamico", 10, 10, 20, RAYWHITE);
            const char* modeStr[] = { "ORBITAL (mouse orbita, rotella zoom)", "FOLLOW (dietro auto, rotella distanza)", "FREE FLY (WASD+mouse, Q/E su/giù, rotella FOV)" };
            DrawText(TextFormat("Camera: %s  [TAB per cambiare]", modeStr[camMode]), 10, 35, 15, LIGHTGRAY);
            DrawText("Auto: W/S accel/brake  A/D sterza  |  1-5: vernice", 10, 55, 15, LIGHTGRAY);
            DrawText(TextFormat("Vel: %.1f km/h  Pos: %.1f, %.1f, %.1f  Yaw: %.1f°", fabsf(carSpeed)*3.6f, carPos.x, carPos.y, carPos.z, carYaw*RAD2DEG), 10, 75, 15, LIGHTGRAY);
            DrawFPS(GetScreenWidth()-90, 10);
        EndDrawing();
    }

    UnloadShader(shader);
    UnloadShader(skyShader);
    UnloadModel(model);
    CloseWindow();
    return 0;
}
