#include <iostream>
#include <vector>
#include <cmath>
#include <array>
#include <algorithm>
#include <filesystem>
#include <GL/glew.h>
#include <SFML/System/Clock.hpp>
#include <SFML/Window.hpp>
#include <windows.h>

#include "Model.h"

using Mat4 = std::array<float, 16>;

static Mat4 Mat4Identity()
{
    Mat4 m{};
    m[0] = 1.0f; m[5] = 1.0f; m[10] = 1.0f; m[15] = 1.0f;
    return m;
}

static Mat4 Mat4Multiply(const Mat4& a, const Mat4& b)
{
    Mat4 r{};
    for (int col = 0; col < 4; ++col)
        for (int row = 0; row < 4; ++row)
        {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k)
                sum += a[k * 4 + row] * b[col * 4 + k];
            r[col * 4 + row] = sum;
        }
    return r;
}

static Mat4 Mat4Translate(float x, float y, float z)
{
    Mat4 m = Mat4Identity();
    m[12] = x; m[13] = y; m[14] = z;
    return m;
}

static Mat4 Mat4Scale(float x, float y, float z)
{
    Mat4 m = Mat4Identity();
    m[0] = x; m[5] = y; m[10] = z;
    return m;
}

static Mat4 Mat4RotateX(float angleRad)
{
    Mat4 m = Mat4Identity();
    float c = std::cos(angleRad);
    float s = std::sin(angleRad);
    m[5] = c; m[6] = -s;
    m[9] = s; m[10] = c;
    return m;
}

static Mat4 Mat4RotateY(float angleRad)
{
    Mat4 m = Mat4Identity();
    float c = std::cos(angleRad);
    float s = std::sin(angleRad);
    m[0] = c; m[2] = s;
    m[8] = -s; m[10] = c;
    return m;
}

static Mat4 Mat4Perspective(float fovRad, float aspect, float nearZ, float farZ)
{
    Mat4 m{};
    float f = 1.0f / std::tan(fovRad * 0.5f);
    m[0] = f / aspect;
    m[5] = f;
    m[10] = (farZ + nearZ) / (nearZ - farZ);
    m[11] = -1.0f;
    m[14] = (2.0f * farZ * nearZ) / (nearZ - farZ);
    return m;
}

static Mat4 Mat4LookAt(const float eye[3], const float center[3], const float up[3])
{
    float f[3] = { center[0] - eye[0], center[1] - eye[1], center[2] - eye[2] };
    float fl = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    if (fl > 0.0f) { f[0] /= fl; f[1] /= fl; f[2] /= fl; }

    float s[3] = {
        f[1] * up[2] - f[2] * up[1],
        f[2] * up[0] - f[0] * up[2],
        f[0] * up[1] - f[1] * up[0]
    };
    float sl = std::sqrt(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
    if (sl > 0.0f) { s[0] /= sl; s[1] /= sl; s[2] /= sl; }

    float u[3] = {
        s[1] * f[2] - s[2] * f[1],
        s[2] * f[0] - s[0] * f[2],
        s[0] * f[1] - s[1] * f[0]
    };

    Mat4 m = Mat4Identity();
    m[0] = s[0]; m[4] = s[1]; m[8] = s[2]; m[12] = -(s[0] * eye[0] + s[1] * eye[1] + s[2] * eye[2]);
    m[1] = u[0]; m[5] = u[1]; m[9] = u[2]; m[13] = -(u[0] * eye[0] + u[1] * eye[1] + u[2] * eye[2]);
    m[2] = -f[0]; m[6] = -f[1]; m[10] = -f[2]; m[14] = (f[0] * eye[0] + f[1] * eye[1] + f[2] * eye[2]);
    return m;
}


void CheckGlError(const char* operation)
{
    GLenum err = glGetError();
    while (err != GL_NO_ERROR)
    {
        std::cerr << "[OpenGL Error]  " << operation
            << ": 0x" << std::hex << err << std::dec << std::endl;
        err = glGetError();
    }
}

void ShaderLog(unsigned int shader)
{
    int infologLen = 0;
    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &infologLen);
    if (infologLen > 1)
    {
        std::vector<char> infoLog(infologLen);
        int charsWritten = 0;
        glGetShaderInfoLog(shader, infologLen, &charsWritten, infoLog.data());
        std::cerr << "[Shader]: " << infoLog.data() << std::endl;
    }
}

void ProgramLog(unsigned int program)
{
    int infologLen = 0;
    glGetProgramiv(program, GL_INFO_LOG_LENGTH, &infologLen);
    if (infologLen > 1)
    {
        std::vector<char> infoLog(infologLen);
        int charsWritten = 0;
        glGetProgramInfoLog(program, infologLen, &charsWritten, infoLog.data());
        std::cerr << "[Program]: " << infoLog.data() << std::endl;
    }
}

GLuint CompileShader(GLenum type, const char* source)
{
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);

    GLint success = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (!success) {
        ShaderLog(shader);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

GLuint CreateShaderProgram(GLuint vert, GLuint frag)
{
    GLuint program = glCreateProgram();
    glAttachShader(program, vert);
    glAttachShader(program, frag);
    glLinkProgram(program);

    GLint success = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &success);
    if (!success) {
        ProgramLog(program);
        glDeleteProgram(program);
        return 0;
    }
    return program;
}


const char* vertexShaderSource = R"glsl(
#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec2 aTexCoord;
layout(location = 2) in vec3 aNormal;

out vec2 vTexCoord;
out vec3 vNormal;
out vec3 vWorldPos;

uniform mat4 u_model;
uniform mat4 u_view;
uniform mat4 u_projection;

void main()
{
    vec4 worldPos = u_model * vec4(aPos, 1.0);
    vTexCoord = aTexCoord;
    vWorldPos = worldPos.xyz;
    // Uniform scale only: normal can be transformed by mat3(u_model)
    vNormal = normalize(mat3(u_model) * aNormal);
    gl_Position = u_projection * u_view * worldPos;
}
)glsl";

const char* fragmentShaderSource = R"glsl(
#version 330 core
in vec2 vTexCoord;
in vec3 vNormal;
in vec3 vWorldPos;
out vec4 FragColor;

uniform sampler2D u_texture;
uniform int u_useTexture;

uniform vec3 u_cameraPos;

// Material of the object
uniform vec3 u_baseColor;
uniform vec3 u_specularColor;
uniform float u_shininess;
// 0 - Phong, 1 - Toon, 2 - Minnaert
uniform int u_shadingModel;

// Light sources 
const int MAX_LIGHTS = 8;
uniform int u_lightCount;
uniform int u_lightType[MAX_LIGHTS]; // 0 - point, 1 - directional, 2 - spot
uniform vec3 u_lightPos[MAX_LIGHTS];
uniform vec3 u_lightDir[MAX_LIGHTS];
uniform vec3 u_lightColor[MAX_LIGHTS];
uniform float u_lightIntensity[MAX_LIGHTS];
uniform float u_lightCosInner[MAX_LIGHTS];
uniform float u_lightCosOuter[MAX_LIGHTS];

// Direction to light i (L) and attenuation.
bool computeLight(int i, vec3 worldPos, out vec3 L, out float attenuation)
{
    int type = u_lightType[i];
    if (type == 1)
    {
        L = normalize(-u_lightDir[i]);
        attenuation = 1.0;
        return true;
    }
    if (type != 0 && type != 2)
        return false;

    vec3 toLight = u_lightPos[i] - worldPos;
    float distanceSquared = dot(toLight, toLight);
    if (distanceSquared < 0.000001)
        return false;

    float distanceToLight = sqrt(distanceSquared);
    L = toLight / distanceToLight;
    attenuation = 1.0 / (1.0 + 0.22 * distanceToLight + 0.20 * distanceSquared);

    if (type == 2)
    {
        float coneCos = dot(normalize(u_lightDir[i]), -L);
        float outerCos = u_lightCosOuter[i];
        if (coneCos <= outerCos)
            return false;

        float coneWidth = max(u_lightCosInner[i] - outerCos, 0.0001);
        attenuation *= smoothstep(0.0, 1.0, (coneCos - outerCos) / coneWidth);
    }
    return true;
}

// Phong shading model
vec3 shadePhong(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedo, vec3 specularColor, float shininess)
{
    float ndotl = max(dot(N, L), 0.0);
    if (ndotl <= 0.0)
        return vec3(0.0);

    vec3 R = reflect(-L, N);
    float spec = pow(max(dot(R, V), 0.0), shininess);
    return radiance * (albedo * ndotl + specularColor * spec);
}

vec3 shadeToon(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedo, vec3 specularColor, float shininess)
{
    float ndotl = max(dot(N, L), 0.0);
    if (ndotl <= 0.0)
        return vec3(0.0);

    float tone = 0.3;
    if (ndotl >= 0.5)
        tone = 1.3;
    else if (ndotl >= 0.2)
        tone = 1.0;

    float highlight = pow(max(dot(reflect(-L, N), V), 0.0), shininess);
    return radiance * (albedo * tone + specularColor * step(0.5, highlight));
}

vec3 shadeOther(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedo, vec3 specularColor, float shininess)
{
    // Minnaert lunar shading.
    const float k = 0.8;
    float ndotl = clamp(dot(N, L), 0.0, 1.0);
    float ndotv = clamp(dot(N, V), -1.0, 1.0);
    float diffuse = pow(ndotl, 1.0 + k) * pow(1.0 - ndotv, 1.0 - k);
    return radiance * albedo * diffuse;
}

vec3 shadeModel(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedo, vec3 specularColor, float shininess)
{
    if (u_shadingModel == 1)
        return shadeToon(N, V, L, radiance, albedo, specularColor, shininess);
    if (u_shadingModel == 2)
        return shadeOther(N, V, L, radiance, albedo, specularColor, shininess);
    return shadePhong(N, V, L, radiance, albedo, specularColor, shininess);
}

void main()
{
    vec3 N = normalize(vNormal);
    vec3 V = normalize(u_cameraPos - vWorldPos);

    vec3 albedo = u_baseColor;
    if (u_useTexture == 1)
        albedo *= texture(u_texture, vTexCoord).rgb;

    vec3 color = albedo * 0.08; // small ambient term

    for (int i = 0; i < u_lightCount; ++i)
    {
        vec3 L;
        float attenuation;
        if (!computeLight(i, vWorldPos, L, attenuation))
            continue;

        vec3 radiance = u_lightColor[i] * u_lightIntensity[i] * attenuation;
        color += shadeModel(N, V, L, radiance, albedo, u_specularColor, u_shininess);
    }

    FragColor = vec4(color, 1.0);
}
)glsl";

constexpr float pi = 3.14159265f;


constexpr int MaxLights = 8;
constexpr int LightTypePoint = 0;
constexpr int LightTypeDirectional = 1;
constexpr int LightTypeSpot = 2;
constexpr int ShadingPhong = 0;
constexpr int ShadingToon = 1;
constexpr int ShadingMinnaert = 2;

struct LightSource
{
    int type;
    float position[3];   
    float direction[3];  
    float color[3];
    float intensity;
    float coneInnerDeg; 
    float coneOuterDeg;  
};

static void ApplyLights(GLuint program, const LightSource* lights, int lightCount)
{
    const int count = std::clamp(lightCount, 0, MaxLights);

    int types[MaxLights] = {};
    float positions[MaxLights][3] = {};
    float directions[MaxLights][3] = {};
    float colors[MaxLights][3] = {};
    float intensities[MaxLights] = {};
    float cosInner[MaxLights] = {};
    float cosOuter[MaxLights] = {};

    for (int i = 0; i < count; ++i)
    {
        const LightSource& light = lights[i];
        types[i] = light.type;
        for (int c = 0; c < 3; ++c)
        {
            positions[i][c] = light.position[c];
            directions[i][c] = light.direction[c];
            colors[i][c] = light.color[c];
        }
        intensities[i] = light.intensity;
        cosInner[i] = std::cos(light.coneInnerDeg * 0.5f * pi / 180.0f);
        cosOuter[i] = std::cos(light.coneOuterDeg * 0.5f * pi / 180.0f);
    }

    GLint loc = glGetUniformLocation(program, "u_lightCount");
    if (loc != -1) glUniform1i(loc, count);

    loc = glGetUniformLocation(program, "u_lightType[0]");
    if (loc != -1) glUniform1iv(loc, count, types);

    loc = glGetUniformLocation(program, "u_lightPos[0]");
    if (loc != -1) glUniform3fv(loc, count, positions[0]);

    loc = glGetUniformLocation(program, "u_lightDir[0]");
    if (loc != -1) glUniform3fv(loc, count, directions[0]);

    loc = glGetUniformLocation(program, "u_lightColor[0]");
    if (loc != -1) glUniform3fv(loc, count, colors[0]);

    loc = glGetUniformLocation(program, "u_lightIntensity[0]");
    if (loc != -1) glUniform1fv(loc, count, intensities);

    loc = glGetUniformLocation(program, "u_lightCosInner[0]");
    if (loc != -1) glUniform1fv(loc, count, cosInner);

    loc = glGetUniformLocation(program, "u_lightCosOuter[0]");
    if (loc != -1) glUniform1fv(loc, count, cosOuter);
}

int main()
{
    SetConsoleOutputCP(CP_UTF8);
    sf::ContextSettings settings;
    settings.depthBits = 24;
    settings.majorVersion = 3;
    settings.minorVersion = 3;
    settings.attributeFlags = sf::ContextSettings::Core;

    sf::Window window(sf::VideoMode({ 800, 600 }, 32), "CGLab14 - Lighting Scene",
        sf::State::Windowed, settings);

    window.setVerticalSyncEnabled(true);
    CheckGlError("SFML window creation");

    glewExperimental = GL_TRUE;
    GLenum glewErr = glewInit();
    if (glewErr != GLEW_OK)
    {
        std::cerr << "GLEW Error: "
            << glewGetErrorString(glewErr) << std::endl;
        return -1;
    }
    CheckGlError("glewInit");

    GLuint vertexShader = CompileShader(GL_VERTEX_SHADER, vertexShaderSource);
    GLuint fragmentShader = CompileShader(GL_FRAGMENT_SHADER, fragmentShaderSource);
    GLuint shaderProgram = vertexShader && fragmentShader
        ? CreateShaderProgram(vertexShader, fragmentShader) : 0;

    if (vertexShader) glDeleteShader(vertexShader);
    if (fragmentShader) glDeleteShader(fragmentShader);
    CheckGlError("shader program creation");
    if (!shaderProgram)
        return -1;

    glEnable(GL_DEPTH_TEST);

    GLint u_viewLoc = glGetUniformLocation(shaderProgram, "u_view");
    GLint u_projLoc = glGetUniformLocation(shaderProgram, "u_projection");
    GLint u_cameraPosLoc = glGetUniformLocation(shaderProgram, "u_cameraPos");
    GLint u_baseColorLoc = glGetUniformLocation(shaderProgram, "u_baseColor");
    GLint u_specularColorLoc = glGetUniformLocation(shaderProgram, "u_specularColor");
    GLint u_shininessLoc = glGetUniformLocation(shaderProgram, "u_shininess");
    GLint u_shadingModelLoc = glGetUniformLocation(shaderProgram, "u_shadingModel");

    struct Material
    {
        float baseColor[3];
        float specularColor[3];
        float shininess;
    };

    struct SceneObject
    {
        const char* objPath;
        const char* texturePath;
        float position[3];  
        float rotationY;   
        float scale;
        Material material;
        int shadingModel;
        Model model;
    };


    SceneObject objects[] = {
        { "assets/moon.obj", "assets/moon.png", { 0.00f, 0.0f, 0.00f }, 0.00f, 0.550f,
            { { 1.0f, 1.0f, 1.0f }, { 0.0f, 0.0f, 0.0f }, 1.0f }, ShadingMinnaert, {} },
        { "assets/keytruck.obj", "assets/keytruck.png", { -1.65f, 0.0f, -1.05f }, 0.55f, 0.225f,
            { { 0.88f, 0.86f, 0.82f }, { 0.30f, 0.30f, 0.30f }, 20.0f }, ShadingToon, {} },
        { "assets/motocompo.obj", "assets/motocompo.png", { 1.85f, 0.0f, -1.00f }, 0.65f, 0.02f,
            { { 1.0f, 1.0f, 1.0f }, { 0.38f, 0.38f, 0.38f }, 30.0f }, ShadingPhong, {} },
        { "assets/psx r32.obj", "assets/r32_pixel_art_texture.png", { 0.00f, 0.0f, 2.00f }, 1.35f, 0.40f,
            { { 1.0f, 1.0f, 1.0f }, { 0.60f, 0.60f, 0.60f }, 48.0f }, ShadingPhong, {} },
        { "assets/penguin.obj", "assets/penguin.png", { -0.05f, 1.85f, 0.15f }, 0.000f, 0.600f,
            { { 1.0f, 1.0f, 1.0f }, { 0.22f, 0.22f, 0.22f }, 16.0f }, ShadingToon, {} }
    };

    for (SceneObject& object : objects)
    {
        if (!std::filesystem::exists(object.texturePath) ||
            !object.model.Load(object.objPath, object.texturePath))
        {
            std::cerr << "Проверьте файлы " << object.objPath
                << " и " << object.texturePath << std::endl;
            glDeleteProgram(shaderProgram);
            return -1;
        }
    }

    constexpr float moveSpeed = 2.5f;
    constexpr float turnSpeed = 1.3f;
    float eye[3] = { 0.0f, 4.2f, 6.9f };
    const float up[3] = { 0.0f, 1.0f, 0.0f };
    float yaw = 0.0f;
    float pitch = -std::atan2(eye[1], eye[2]);
    auto windowSize = window.getSize();

    // Направление задаёт, куда светит источник. Углы прожектора — полная ширина конуса.
    const LightSource lights[] = {
        // Солнце освещает всю сцену.
        { LightTypeDirectional, { 0.0f, 0.0f, 0.0f }, { 0.35f, -1.0f, -0.45f },
            { 1.0f, 0.97f, 0.89f }, 0.65f, 0.0f, 0.0f },
        // Фонарь направлен на пингвина и верхнюю часть луны.
        { LightTypeSpot, { 2.4f, 4.2f, 2.8f }, { -2.45f, -2.0f, -2.65f },
            { 0.72f, 0.84f, 1.0f }, 2.6f, 22.0f, 44.0f },
        // Две лампы освещают ближайшие объекты с разных сторон.
        { LightTypePoint, { -2.6f, 1.6f, 0.25f }, { 0.0f, 0.0f, 0.0f },
            { 1.0f, 0.70f, 0.45f }, 1.0f, 0.0f, 0.0f },
        { LightTypePoint, { 2.6f, 1.5f, 0.55f }, { 0.0f, 0.0f, 0.0f },
            { 0.55f, 0.76f, 1.0f }, 1.55f, 0.0f, 0.0f }
    };

    glUseProgram(shaderProgram);
    ApplyLights(shaderProgram, lights, static_cast<int>(sizeof(lights) / sizeof(lights[0])));
    glUseProgram(0);

    sf::Clock frameClock;
    bool running = true;
    while (running)
    {
        while (auto event = window.pollEvent())
        {
            if (event->is<sf::Event::Closed>())
                running = false;
            if (const auto* resized = event->getIf<sf::Event::Resized>())
                windowSize = resized->size;
            if (event->is<sf::Event::KeyPressed>())
            {
                auto key = event->getIf<sf::Event::KeyPressed>();
                if (key && key->code == sf::Keyboard::Key::Escape)
                    running = false;
            }
        }
        if (!running)
            break;

        const float deltaTime = std::clamp(frameClock.restart().asSeconds(), 0.0f, 0.1f);
        if (windowSize.x == 0 || windowSize.y == 0)
            continue;

        using Key = sf::Keyboard::Scancode;
        const bool focused = window.hasFocus();
        if (focused)
        {
            if (sf::Keyboard::isKeyPressed(Key::Left))  yaw -= turnSpeed * deltaTime;
            if (sf::Keyboard::isKeyPressed(Key::Right)) yaw += turnSpeed * deltaTime;
            if (sf::Keyboard::isKeyPressed(Key::Up))    pitch += turnSpeed * deltaTime;
            if (sf::Keyboard::isKeyPressed(Key::Down))  pitch -= turnSpeed * deltaTime;
            pitch = std::clamp(pitch, -1.55f, 1.55f);
        }

        const float forward[3] = {
            std::cos(pitch) * std::sin(yaw),
            std::sin(pitch),
            -std::cos(pitch) * std::cos(yaw)
        };
        if (focused)
        {
            float distance = 0.0f;
            if (sf::Keyboard::isKeyPressed(Key::W)) distance += moveSpeed * deltaTime;
            if (sf::Keyboard::isKeyPressed(Key::S)) distance -= moveSpeed * deltaTime;
            for (int axis = 0; axis < 3; ++axis)
                eye[axis] += forward[axis] * distance;

            if (sf::Keyboard::isKeyPressed(Key::E)) eye[1] += moveSpeed * deltaTime;
            if (sf::Keyboard::isKeyPressed(Key::Q)) eye[1] -= moveSpeed * deltaTime;
        }

        const float center[3] = { eye[0] + forward[0], eye[1] + forward[1], eye[2] + forward[2] };
        Mat4 view = Mat4LookAt(eye, center, up);
        const float aspect = static_cast<float>(windowSize.x) / static_cast<float>(windowSize.y);
        Mat4 projection = Mat4Perspective(45.0f * pi / 180.0f, aspect, 0.1f, 100.0f);
        glViewport(0, 0, windowSize.x, windowSize.y);

        glClearColor(0.05f, 0.05f, 0.1f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        CheckGlError("glClear");

        glUseProgram(shaderProgram);

        if (u_viewLoc != -1)   glUniformMatrix4fv(u_viewLoc, 1, GL_FALSE, view.data());
        if (u_projLoc != -1)   glUniformMatrix4fv(u_projLoc, 1, GL_FALSE, projection.data());
        if (u_cameraPosLoc != -1) glUniform3f(u_cameraPosLoc, eye[0], eye[1], eye[2]);

        for (const SceneObject& object : objects)
        {
            const Material& material = object.material;
            glUniform3f(u_baseColorLoc, material.baseColor[0], material.baseColor[1], material.baseColor[2]);
            glUniform3f(u_specularColorLoc, material.specularColor[0], material.specularColor[1], material.specularColor[2]);
            glUniform1f(u_shininessLoc, material.shininess);
            glUniform1i(u_shadingModelLoc, object.shadingModel);

            const float* center = object.model.GetBoundsCenter();
            const float* size = object.model.GetBoundsSize();
            const float centerY = object.position[1] + size[1] * object.scale * 0.5f;

            Mat4 modelMat = Mat4Translate(object.position[0], centerY, object.position[2]);
            modelMat = Mat4Multiply(modelMat, Mat4RotateY(object.rotationY));
            modelMat = Mat4Multiply(modelMat, Mat4Scale(object.scale, object.scale, object.scale));
            modelMat = Mat4Multiply(modelMat, Mat4Translate(-center[0], -center[1], -center[2]));

            object.model.Draw(shaderProgram, modelMat.data());
        }

        glBindVertexArray(0);
        glUseProgram(0);

        window.display();
    }

    glDeleteProgram(shaderProgram);
    CheckGlError("cleanup");

    return 0;
}
