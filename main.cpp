#include "Supernova.hpp"
#include "StellarHydro.hpp"
#include <iostream>
#include <algorithm>
#include <vector>
#include <string>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <random>
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#include <cmath>
#include <cstddef>
#include <glad/gl.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

class blackhole {
private:
    float mass;
    float r_s;
    float visualRadius;
    glm::vec3 position;

public:
    blackhole(float massValue, const glm::vec3& positionValue)
        : mass(massValue),
          r_s(2.0f * massValue),
          visualRadius(2.0f * massValue),
          position(positionValue)
    {}
    float getMass()                const { return mass; }
    float scharwazis() const { return r_s; }
    float getvisualradius()        const { return visualRadius; }
    const glm::vec3& getposition() const { return position; }
};

class Camera {
private:
    glm::vec3 position;
    glm::vec3 front   = glm::vec3(0.0f, 0.0f, -1.0f);
    glm::vec3 right   = glm::vec3(1.0f, 0.0f,  0.0f);
    glm::vec3 up      = glm::vec3(0.0f, 1.0f,  0.0f);
    const glm::vec3 worldUp = glm::vec3(0.0f, 1.0f, 0.0f);
    float yaw   = -90.0f;
    float pitch =   0.0f;
    float moveSpeed        = 4.0f;
    float mouseSensitivity = 0.1f;

    void updateVectors() {
        const float yawRad   = glm::radians(yaw);
        const float pitchRad = glm::radians(pitch);
        glm::vec3 f;
        f.x = std::cos(yawRad) * std::cos(pitchRad);
        f.y = std::sin(pitchRad);
        f.z = std::sin(yawRad) * std::cos(pitchRad);
        front = glm::normalize(f);
        right = glm::normalize(glm::cross(front, worldUp));
        up    = glm::normalize(glm::cross(right, front));
    }

public:
    explicit Camera(const glm::vec3& startPosition) : position(startPosition) {
        updateVectors();}

    const glm::vec3& getposition() const { return position; }

    glm::mat4 getViewMatrix() const {
        return glm::lookAt(position, position + front, up);
    }

    void processKeyboard(GLFWwindow* window, float deltaTime) {
        float speed = moveSpeed * deltaTime;
        if (glfwGetKey(window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS) speed *= 7.0f;
        if (glfwGetKey(window, GLFW_KEY_W)          == GLFW_PRESS) position += front   * speed;
        if (glfwGetKey(window, GLFW_KEY_S)          == GLFW_PRESS) position -= front   * speed;
        if (glfwGetKey(window, GLFW_KEY_A)          == GLFW_PRESS) position -= right   * speed;
        if (glfwGetKey(window, GLFW_KEY_D)          == GLFW_PRESS) position += right   * speed;
        if (glfwGetKey(window, GLFW_KEY_SPACE)      == GLFW_PRESS) position += worldUp * speed;
        if (glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS) position -= worldUp * speed;
    }
    void processMouse(double xoffset, double yoffset) {
        yaw   += static_cast<float>(xoffset) * mouseSensitivity;
        pitch += static_cast<float>(yoffset) * mouseSensitivity;
        if (pitch >  89.0f) pitch =  89.0f;
        if (pitch < -89.0f) pitch = -89.0f;
        updateVectors();
    }

    void processScroll(double yoffset) {
        moveSpeed += static_cast<float>(yoffset) * 0.5f;
        if (moveSpeed <  0.5f) moveSpeed =  0.5f;
        if (moveSpeed > 30.0f) moveSpeed = 30.0f;
    }};

class particle {
public:
    float mass, r, phi, drdTau, L;
    glm::vec3 eR, ePhi;
    float tiltDegrees;

    particle(
        float massValue   = 1.0f,
        float r0          = 10.0f,
        float phi0        = 0.0f,
        float drdTau0     = 0.0f,
        float L0          = 0.0f,
        float tiltDeg     = 25.0f
    )
        : mass(massValue), r(r0), phi(phi0), drdTau(drdTau0), L(L0),
          tiltDegrees(tiltDeg),
          eR(1.0f, 0.0f, 0.0f),
          ePhi(0.0f, 0.0f, 1.0f)
    {
        const float tiltRad = glm::radians(tiltDeg);
        eR   = glm::vec3(1.0f, 0.0f, 0.0f);
        ePhi = glm::normalize(glm::vec3(0.0f, -std::sin(tiltRad), std::cos(tiltRad)));
    }

    void update(float dTau, float M, float rs) {
        if (r <= rs || !std::isfinite(r)) { r = 0.0f; return; }

        auto accel = [&](float radius) -> float {
            if (!std::isfinite(radius) || radius <= rs) return 0.0f;
            const float r2 = radius * radius;
            const float r3 = r2 * radius;
            const float r4 = r3 * radius;
            return -M / r2 + (L * L) / r3 - (3.0f * M * L * L) / r4;
        };

        const float k1_r = drdTau,                    k1_v = accel(r);
        const float k2_r = drdTau + 0.5f*dTau*k1_v,  k2_v = accel(r + 0.5f*dTau*k1_r);
        const float k3_r = drdTau + 0.5f*dTau*k2_v,  k3_v = accel(r + 0.5f*dTau*k2_r);
        const float k4_r = drdTau +      dTau*k3_v,  k4_v = accel(r +      dTau*k3_r);
        r      += (dTau / 6.0f) * (k1_r + 2.0f*k2_r + 2.0f*k3_r + k4_r);
        drdTau += (dTau / 6.0f) * (k1_v + 2.0f*k2_v + 2.0f*k3_v + k4_v);
        if (!std::isfinite(r) || r <= rs) { r = 0.0f; return; }
        phi += (L / (r * r)) * dTau;
    }
    glm::vec3 getposition(const glm::vec3& holePosition) const {
        return holePosition + r * (std::cos(phi) * eR + std::sin(phi) * ePhi);}

    glm::vec3 Orbital() const {
        float dphiDtau = (r > 0.001f) ? (L / (r * r)) : 0.0f;
        glm::vec3 tangent = -std::sin(phi) * eR + std::cos(phi) * ePhi;
        return tangent * (dphiDtau * r);
    }
    float getMass() const { return mass; }};

struct dustParticle {
    float radius;
    float phi;
    float angularSpeed;
    float height;
    float size;
    float intensity;
    float aspect;
};

struct DustVertex {
    float radius;
    float phi;
    float angularSpeed;
    float height;
    float size;
    float intensity;
    float aspect;
    glm::vec3 fixedPosition;
    float isFixed;
};

static bool menuMode = false; // TAB alterna: true = mouse livre para o menu

void scrollback(GLFWwindow* window, double xoffset, double yoffset) {
    (void)xoffset;
    if (menuMode) return;
    Camera* cam = static_cast<Camera*>(glfwGetWindowUserPointer(window));
    if (cam) cam->processScroll(yoffset);
}

static bool   firstMouse = true;
static double lastMouseX = 0.0;
static double lastMouseY = 0.0;

void mouse_callback(GLFWwindow* window, double xpos, double ypos) {
    if (menuMode) { firstMouse = true; return; }
    if (firstMouse) { lastMouseX = xpos; lastMouseY = ypos; firstMouse = false; }
    const double xoffset = xpos - lastMouseX;
    const double yoffset = lastMouseY - ypos;
    lastMouseX = xpos; lastMouseY = ypos;
    Camera* cam = static_cast<Camera*>(glfwGetWindowUserPointer(window));
    if (cam) cam->processMouse(xoffset, yoffset);
}

std::string loadShaderFile(const std::string& relativePath, const std::filesystem::path& executableDirectory) {
    std::vector<std::filesystem::path> bases;
    bases.push_back(std::filesystem::current_path());
    bases.push_back(executableDirectory);
    for (const auto& base : bases) {
        std::filesystem::path candidateBase = base;
        for (int depth = 0; depth < 7; ++depth) {
            std::filesystem::path candidate = candidateBase / relativePath;
            std::ifstream file(candidate, std::ios::binary);
            if (file) {
                std::ostringstream contents;
                contents << file.rdbuf();
                return contents.str();
            }
            if (candidateBase.empty() || candidateBase == candidateBase.root_path()) break;
            candidateBase = candidateBase.parent_path();
        }
    }
    std::cerr << "Nao foi possivel carregar o shader: " << relativePath << '\n';
    return {};
}

GLuint compilashader(GLenum type, const std::string& source) {
    GLuint shader = glCreateShader(type);
    const char* sourceText = source.c_str();
    glShaderSource(shader, 1, &sourceText, nullptr);
    glCompileShader(shader);
    GLint success = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (success != GL_TRUE) {
        char infoLog[2048] = {};
        glGetShaderInfoLog(shader, 2048, nullptr, infoLog);
        std::cerr << "Erro no shader:\n" << infoLog << '\n';
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

GLuint linkProgram(GLuint vs, GLuint fs) {
    GLuint program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);
    GLint success = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &success);
    if (success != GL_TRUE) {
        char infoLog[2048] = {};
        glGetProgramInfoLog(program, 2048, nullptr, infoLog);
        std::cerr << "Erro ao linkar shaders:\n" << infoLog << '\n';
        glDeleteProgram(program);
        glDeleteShader(vs);
        glDeleteShader(fs);
        return 0;
    }
    glDeleteShader(vs);
    glDeleteShader(fs);
    return program;
}

GLuint createQuadShaderProgram(const std::string& vertexSource, const std::string& fragmentSource) {
    GLuint vs = compilashader(GL_VERTEX_SHADER, vertexSource);
    GLuint fs = compilashader(GL_FRAGMENT_SHADER, fragmentSource);
    if (vs == 0 || fs == 0) { if (vs) glDeleteShader(vs); if (fs) glDeleteShader(fs); return 0; }
    return linkProgram(vs, fs);
}

GLuint createDustShaderProgram(const std::string& vertexSource, const std::string& fragmentSource) {
    GLuint vs = compilashader(GL_VERTEX_SHADER, vertexSource);
    GLuint fs = compilashader(GL_FRAGMENT_SHADER, fragmentSource);
    if (vs == 0 || fs == 0) { if (vs) glDeleteShader(vs); if (fs) glDeleteShader(fs); return 0; }
    return linkProgram(vs, fs);
}

bool resizeBloomBuffers(
    int width, int height, int bloomWidth, int bloomHeight,
    GLuint sceneFBO, GLuint sceneTexture, GLuint sceneRBO,
    GLuint pingpongFBO[2], GLuint pingpongColorbuffers[2]
) {
    glBindTexture(GL_TEXTURE_2D, sceneTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB16F, width, height, 0, GL_RGB, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glBindFramebuffer(GL_FRAMEBUFFER, sceneFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sceneTexture, 0);
    glBindRenderbuffer(GL_RENDERBUFFER, sceneRBO);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, sceneRBO);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return false;
    }

    for (int i = 0; i < 2; ++i) {
        glBindTexture(GL_TEXTURE_2D, pingpongColorbuffers[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB16F, bloomWidth, bloomHeight, 0, GL_RGB, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindFramebuffer(GL_FRAMEBUFFER, pingpongFBO[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, pingpongColorbuffers[i], 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            return false;
        }
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return true;
}

bool createDiskDustBuffer(int size, GLuint framebuffer, GLuint texture) {
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB16F, size, size, 0, GL_RGB, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    const bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return complete;
}

GLuint loadEquirectangular(const char* path) {
    stbi_set_flip_vertically_on_load(true);
    int width = 0, height = 0, channels = 0;
    float* data = stbi_loadf(path, &width, &height, &channels, 3);
    if (!data) {
        std::cerr<<"Erro ao carregar HDR: "<< path << '\n';
        std::cerr<< "Motivo: "<< stbi_failure_reason() << '\n';
        return 0;
    }
    if (width <= 0 || height <= 0) {
        std::cerr <<"imagem tem dimensoes q nao funciona.\n";
        stbi_image_free(data);
        return 0;
    }
    const int originalWidth = width;
    const int originalHeight = height;
    const int maxDimension = 2048;
    if (std::max(width, height) > maxDimension) {
        const float scale = static_cast<float>(maxDimension) / static_cast<float>(std::max(width, height));
        const int reducedWidth = std::max(1, static_cast<int>(width * scale));
        const int reducedHeight = std::max(1, static_cast<int>(height * scale));
        for (int y = 0; y < reducedHeight; ++y) {
            const int sourceY = std::min(height - 1, static_cast<int>((static_cast<double>(y) / reducedHeight) * height));
            for (int x = 0; x < reducedWidth; ++x) {
                const int sourceX = std::min(width - 1, static_cast<int>((static_cast<double>(x) / reducedWidth) * width));
                const std::size_t sourceIndex = (static_cast<std::size_t>(sourceY) * width + sourceX) * 3;
                const std::size_t targetIndex = (static_cast<std::size_t>(y) * reducedWidth + x) * 3;
                data[targetIndex] = data[sourceIndex];
                data[targetIndex + 1] = data[sourceIndex + 1];
                data[targetIndex + 2] = data[sourceIndex + 2];
            }
        }
        width = reducedWidth;
        height = reducedHeight;
    }
    GLuint texID = 0;
    glGenTextures(1, &texID);
    glBindTexture(GL_TEXTURE_2D, texID);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB16F, width, height, 0, GL_RGB, GL_FLOAT, data);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D, 0);
    stbi_image_free(data);
    std::cout<<"HDR carregado: "<< path << " (" << originalWidth << "x" << originalHeight << " -> " << width << "x" << height << ")\n";
    return texID;
}
GLuint createfullsecreen() {
    float verts[] = { -1.f,-1.f,  1.f,-1.f,  1.f,1.f,  -1.f,1.f };
    unsigned int idx[] = { 0,1,2, 0,2,3 };
    GLuint vao, vbo, ebo;
    glGenVertexArrays(1, &vao); glGenBuffers(1, &vbo); glGenBuffers(1, &ebo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(idx), idx, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
    glEnableVertexAttribArray(0);
    glBindVertexArray(0);
    return vao;
}

float kerrISCO(float spin) {
    const float a = std::clamp(spin, -0.998f, 0.998f);
    const float z1 = 1.0f + std::cbrt(1.0f - a * a) * (std::cbrt(1.0f + a) + std::cbrt(1.0f - a));
    const float z2 = std::sqrt(3.0f * a * a + z1 * z1);
    const float direction = a >= 0.0f ? 1.0f : -1.0f;
    return 3.0f + z2 - direction * std::sqrt(std::max((3.0f - z1) * (3.0f + z1 + 2.0f * z2), 0.0f));
}

void kerrCircularOrbit(float radius, float spin, float& energy, float& angularMomentum, float& omega) {
    const float sqrtR = std::sqrt(radius);
    const float r32 = radius * sqrtR;
    const float denominator = std::pow(radius, 0.75f) * std::sqrt(std::max(r32 - 3.0f * sqrtR + 2.0f * spin, 0.000001f));
    energy = (r32 - 2.0f * sqrtR + spin) / denominator;
    angularMomentum = (radius * radius - 2.0f * spin * sqrtR + spin * spin) / denominator;
    omega = 1.0f / (r32 + spin);
}

GLuint createNovikovThorneFluxTexture(int count, float spin, float outerRadius) {
    const float innerRadius = kerrISCO(spin);
    std::vector<float> flux(static_cast<std::size_t>(count), 0.0f);
    float maximumFlux = 0.0f;
    float accumulatedIntegral = 0.0f;
    float previousRadius = innerRadius;
    float previousIntegrand = 0.0f;

    for (int i = 1; i < count; ++i) {
        const float radius = innerRadius + (outerRadius - innerRadius) * static_cast<float>(i) / static_cast<float>(count - 1);
        float energy = 0.0f, angularMomentum = 0.0f, omega = 0.0f;
        kerrCircularOrbit(radius, spin, energy, angularMomentum, omega);
        const float epsilon = std::max(radius * 0.0001f, 0.00001f);
        float lowerEnergy = 0.0f, lowerL = 0.0f, lowerOmega = 0.0f;
        float upperEnergy = 0.0f, upperL = 0.0f, upperOmega = 0.0f;
        kerrCircularOrbit(std::max(innerRadius + 0.00001f, radius - epsilon), spin, lowerEnergy, lowerL, lowerOmega);
        kerrCircularOrbit(radius + epsilon, spin, upperEnergy, upperL, upperOmega);
        const float dLdr = (upperL - lowerL) / (radius + epsilon - std::max(innerRadius + 0.00001f, radius - epsilon));
        const float currentIntegrand = (energy - omega * angularMomentum) * dLdr;
        accumulatedIntegral += 0.5f * (previousIntegrand + currentIntegrand) * (radius - previousRadius);
        const float dOmegaDr = -1.5f * std::sqrt(radius) / std::pow(std::pow(radius, 1.5f) + spin, 2.0f);
        const float energyTerm = energy - omega * angularMomentum;
        const float value = -dOmegaDr * accumulatedIntegral / (4.0f * 3.14159265359f * radius * energyTerm * energyTerm);
        flux[static_cast<std::size_t>(i)] = std::max(value, 0.0f);
        maximumFlux = std::max(maximumFlux, flux[static_cast<std::size_t>(i)]);
        previousRadius = radius;
        previousIntegrand = currentIntegrand;
    }

    if (maximumFlux > 0.0f) {
        for (float& value : flux) value /= maximumFlux;
    }

    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_1D, texture);
    glTexImage1D(GL_TEXTURE_1D, 0, GL_R32F, count, 0, GL_RED, GL_FLOAT, flux.data());
    glTexParameteri(GL_TEXTURE_1D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_1D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_1D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_1D, 0);
    return texture;
}

dustParticle spawnDustParticle(std::mt19937& rng, float innerRadius, float spin, float outerRadius) {
    std::uniform_real_distribution<float> radial(0.0f, 1.0f);
    std::uniform_real_distribution<float> angle(0.0f, 6.2831853f);
    std::normal_distribution<float> height(0.0f, 0.14f);
    std::uniform_real_distribution<float> size(1.0f, 2.8f);
    std::uniform_real_distribution<float> intensity(0.22f, 0.72f);
    std::uniform_real_distribution<float> aspect(1.15f, 2.1f);
    const float radius = innerRadius + (outerRadius - innerRadius) * std::pow(radial(rng), 1.3f);
    const float clampedHeight = glm::clamp(height(rng), -0.45f, 0.45f);
    return dustParticle{
        radius,
        angle(rng),
        1.0f / (std::pow(radius, 1.5f) + spin),
        clampedHeight,
        size(rng),
        intensity(rng),
        aspect(rng)
    };
}

particle spawndiskpaerticule(float tiltDeg, std::mt19937& rng, float M) {
    std::uniform_real_distribution<float> radius(6.0f * M, 20.0f * M);
    std::uniform_real_distribution<float> angle(0.0f, 6.2831853f);
    const float r0   = radius(rng);
    const float phi0 = angle(rng);
    const float L0   = r0 * std::sqrt(M / std::max(r0 - 3.0f * M, 0.01f));
    return particle(1.0f, r0, phi0, 0.0f, L0, tiltDeg);
}

void framecallback(GLFWwindow* window, int width, int height) {
    (void)window;
    glViewport(0, 0, width, height);
}

// Aproximacao CIE 1931 por gaussianas, integrada sobre o espectro de Planck.
glm::vec3 stellarColor(float temperature) {
    double X=0, Y=0, Z=0;
    auto g=[](double w,double m,double l,double r) {
        double t=(w-m)*(w<m?l:r); return std::exp(-0.5*t*t);
    };
    for(int w=380;w<=780;w+=5) {
        double b=std::pow(550.0/w,5)/std::expm1(1.438776877e7/(w*temperature));
        X+=b*(1.056*g(w,599.8,.0264,.0323)+.362*g(w,442,.0624,.0374)-.065*g(w,501.1,.049,.0382));
        Y+=b*(.821*g(w,568.8,.0213,.0247)+.286*g(w,530.9,.0613,.0322));
        Z+=b*(1.217*g(w,437,.0845,.0278)+.681*g(w,459,.0385,.0725));
    }
    glm::vec3 rgb(std::max(0.0,3.2406*X-1.5372*Y-.4986*Z),
                  std::max(0.0,-.9689*X+1.8758*Y+.0415*Z),
                  std::max(0.0,.0557*X-.2040*Y+1.0570*Z));
    return rgb/std::max({rgb.r,rgb.g,rgb.b,0.000001f});
}

int main(int argc, char** argv) {
    (void)argc;
    const std::filesystem::path executableDirectory = std::filesystem::absolute(argv[0]).parent_path();
    if (!glfwInit()) { std::cerr<< "Erro ao inicializar GLFW\n"; return -1; }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(1280, 720, "star simulator", nullptr, nullptr);
    if (!window) { std::cerr<< "Erro ao criar janela\n"; glfwTerminate(); return -1; }

    glfwMakeContextCurrent(window);
    if (!gladLoadGL(reinterpret_cast<GLADloadfunc>(glfwGetProcAddress))) {
        std::cerr<< "Erro ao inicializar GLAD\n";
        glfwDestroyWindow(window); glfwTerminate(); return -1;
    }

    glfwSetFramebufferSizeCallback(window, framecallback);
    int iw = 0, ih = 0;
    glfwGetFramebufferSize(window, &iw, &ih);
    glViewport(0, 0, iw, ih);
    glEnable(GL_DEPTH_TEST);
    glfwSwapInterval(1);

    blackhole hole(1.0f, glm::vec3(0.0f, 0.0f, 0.0f));
    const float diskTiltDegrees = 25.0f;
    float dimensionlessSpin = 0.85f;
    float kerrSpin = 0.0f, diskInnerRadius = 0.0f, diskOuterRadius = 0.0f; // preenchidos em rebuildDisk
    const int   N               = 900;   // maximo de particulas (o menu escolhe quantas usar)
    const int   DUST_COUNT      = 60000; // maximo de poeira
    int   activeN = N, activeDust = DUST_COUNT;
    float timeScale = 1.0f, bloomStrength = 1.25f, uiMass = hole.getMass();
    // 0 estrela, 1 supernova, 2 buraco negro, 3 ana branca, 4 estrela de neutrons.
    int stellarStage = 7, remnantStage = 4;
    float lifeAge = 0.0f;
    bool autoLife = true;
    float initialRadius = 6.0f, initialTemperature = 18000.0f;
    float neutronAge = 0.0f;
    bool pulsarBeams = true;
    float pulsarPhase = 0.0f, pulsarRate = 0.7f, pulsarTilt = 55.0f, pulsarOpening = 12.0f, pulsarIntensity = 2.0f;
    float stellarMass = 15.0f, stellarRadius = 6.0f, stellarTemperature = 18000.0f;
    float coreMass = 1.8f, explosionAge = 0.0f;
    Supernova supernova;
    StellarHydro hydro;
    const double minField=0,maxField=100,minTurb=0,maxTurb=.3;
    int stellarParticles = 128;
    bool fuelExhausted = false;
    float collapseAge = 0.0f, collapseStartRadius = 3.0f;
    bool collapseFromExplosion = false;
    bool accretionDisk = false;
    float collapseTemperature = 18000.0f;
    auto beginCollapse = [&](bool fromExplosion) {
        collapseAge = 0.0f;
        collapseFromExplosion = fromExplosion;
        collapseStartRadius = fromExplosion ? 6.0f : 12.0f;
        collapseTemperature = fromExplosion ? 50000.0f : stellarTemperature;
        accretionDisk = false;
        stellarStage = 5;
    };
    std::mt19937 rng(42);

//disco
    std::vector<particle> particles(N);
    std::vector<DustVertex> dustVertices(DUST_COUNT + N);
    // Recalcula tudo que depende de massa/spin e reinicia o disco.
    auto rebuildDisk = [&]() {
        const float M = hole.getMass();
        kerrSpin = dimensionlessSpin * M;
        diskInnerRadius = kerrISCO(dimensionlessSpin) * M;
        diskOuterRadius = 20.0f * M;
        for (auto& p : particles) p = spawndiskpaerticule(diskTiltDegrees, rng, M);
        for (int i = 0; i < DUST_COUNT; ++i) {
            const dustParticle d = spawnDustParticle(rng, diskInnerRadius, kerrSpin, diskOuterRadius);
            dustVertices[i] = DustVertex{d.radius, d.phi, d.angularSpeed, d.height, d.size, d.intensity, d.aspect, glm::vec3(0.0f), 0.0f};
        }
        for (int i = 0; i < N; ++i)
            dustVertices[DUST_COUNT + i] = DustVertex{
                0.0f, particles[i].phi, 0.0f, 0.0f, 3.0f, 0.95f, 1.8f,
                particles[i].getposition(hole.getposition()), 1.0f
            };
    };
    rebuildDisk();


    Camera camera(glm::vec3(0.0f, 5.0f, 25.0f));
    glfwSetWindowUserPointer(window, &camera);
    glfwSetScrollCallback(window, scrollback);
    glfwSetCursorPosCallback(window, mouse_callback);
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

    const std::string fullscreenVertexSource = loadShaderFile("Shaders/fullscreen.vert", executableDirectory);
    const std::string kerrFragmentSource = loadShaderFile("Shaders/kerr_disk.frag", executableDirectory);
    const std::string dustVertexSource = loadShaderFile("Shaders/dust.vert", executableDirectory);
    const std::string dustFragmentSource = loadShaderFile("Shaders/dust.frag", executableDirectory);
    const std::string bloomFragmentSource = loadShaderFile("Shaders/bloom.frag", executableDirectory);
    const std::string bloomCompositeFragmentSource = loadShaderFile("Shaders/bloom_composite.frag", executableDirectory);
    if (fullscreenVertexSource.empty() || kerrFragmentSource.empty() || dustVertexSource.empty() || dustFragmentSource.empty() || bloomFragmentSource.empty() || bloomCompositeFragmentSource.empty()) {
        glfwDestroyWindow(window); glfwTerminate(); return -1;
    }
    GLuint quadShaderProgram = createQuadShaderProgram(fullscreenVertexSource, kerrFragmentSource);
    GLuint dustShaderProgram = createDustShaderProgram(dustVertexSource, dustFragmentSource);
    GLuint bloomShaderProgram = createQuadShaderProgram(fullscreenVertexSource, bloomFragmentSource);
    GLuint bloomCompositeProgram = createQuadShaderProgram(fullscreenVertexSource, bloomCompositeFragmentSource);
    if (quadShaderProgram == 0 || dustShaderProgram == 0 || bloomShaderProgram == 0 || bloomCompositeProgram == 0) {
        glfwDestroyWindow(window); glfwTerminate(); return -1;
    }
    GLuint hdrTexture = loadEquirectangular("HDR_multi_nebulae_1.hdr");
    if (hdrTexture == 0)
        hdrTexture = loadEquirectangular("../HDR_multi_nebulae_1.hdr");
    if (hdrTexture == 0) {
        glfwDestroyWindow(window); glfwTerminate(); return -1;
    }
    GLuint diskFluxTexture = createNovikovThorneFluxTexture(512, dimensionlessSpin, diskOuterRadius / hole.getMass());
    GLuint quadVAO = createfullsecreen();
    GLuint dustVAO = 0, dustVBO = 0;
    glGenVertexArrays(1, &dustVAO);
    glGenBuffers(1, &dustVBO);
    glBindVertexArray(dustVAO);
    glBindBuffer(GL_ARRAY_BUFFER, dustVBO);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(dustVertices.size() * sizeof(DustVertex)), dustVertices.data(), GL_DYNAMIC_DRAW);
    glVertexAttribPointer(0, 1, GL_FLOAT, GL_FALSE, sizeof(DustVertex), reinterpret_cast<void*>(offsetof(DustVertex, radius)));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, sizeof(DustVertex), reinterpret_cast<void*>(offsetof(DustVertex, phi)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, sizeof(DustVertex), reinterpret_cast<void*>(offsetof(DustVertex, angularSpeed)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(DustVertex), reinterpret_cast<void*>(offsetof(DustVertex, height)));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, sizeof(DustVertex), reinterpret_cast<void*>(offsetof(DustVertex, size)));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(5, 1, GL_FLOAT, GL_FALSE, sizeof(DustVertex), reinterpret_cast<void*>(offsetof(DustVertex, intensity)));
    glEnableVertexAttribArray(5);
    glVertexAttribPointer(6, 1, GL_FLOAT, GL_FALSE, sizeof(DustVertex), reinterpret_cast<void*>(offsetof(DustVertex, aspect)));
    glEnableVertexAttribArray(6);
    glVertexAttribPointer(7, 3, GL_FLOAT, GL_FALSE, sizeof(DustVertex), reinterpret_cast<void*>(offsetof(DustVertex, fixedPosition)));
    glEnableVertexAttribArray(7);
    glVertexAttribPointer(8, 1, GL_FLOAT, GL_FALSE, sizeof(DustVertex), reinterpret_cast<void*>(offsetof(DustVertex, isFixed)));
    glEnableVertexAttribArray(8);
    glBindVertexArray(0);
    GLuint sceneFBO = 0, sceneTexture = 0, sceneRBO = 0;
    GLuint pingpongFBO[2] = {};
    GLuint pingpongColorbuffers[2] = {};
    const int diskDustMapSize = 512;
    GLuint diskDustFBO = 0, diskDustTexture = 0;
    glGenFramebuffers(1, &diskDustFBO);
    glGenTextures(1, &diskDustTexture);
    if (!createDiskDustBuffer(diskDustMapSize, diskDustFBO, diskDustTexture)) {
        std::cerr << "Erro ao criar a textura de poeira do disco\n";
        glfwDestroyWindow(window); glfwTerminate(); return -1;
    }
    glGenFramebuffers(1, &sceneFBO);
    glGenTextures(1, &sceneTexture);
    glGenRenderbuffers(1, &sceneRBO);
    glGenFramebuffers(2, pingpongFBO);
    glGenTextures(2, pingpongColorbuffers);
    int raytraceWidth = std::max(iw / 2, 1);
    int raytraceHeight = std::max(ih / 2, 1);
    int sceneWidth = raytraceWidth;
    int sceneHeight = raytraceHeight;
    int bloomWidth = std::max(raytraceWidth / 2, 1);
    int bloomHeight = std::max(raytraceHeight / 2, 1);
    if (!resizeBloomBuffers(raytraceWidth, raytraceHeight, bloomWidth, bloomHeight, sceneFBO, sceneTexture, sceneRBO, pingpongFBO, pingpongColorbuffers)) {
        std::cerr<< "Erro ao criar framebuffers do Bloom\n";
        glfwDestroyWindow(window); glfwTerminate(); return -1;
    }
    glEnable(GL_PROGRAM_POINT_SIZE);
    const float kerrHorizonRadius = hole.getMass() + std::sqrt(hole.getMass() * hole.getMass() - kerrSpin * kerrSpin);
    std::cout<<"OpenGL: "<< reinterpret_cast<const char*>(glGetString(GL_VERSION)) << '\n';
    std::cout<<"Spin: "<<dimensionlessSpin<<" | Horizonte Kerr: "<<kerrHorizonRadius<<" | ISCO: "<<diskInnerRadius<<'\n';
    double lastFrame    = glfwGetTime();
    float dustSimulationTime = 0.0f;
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // Depois dos callbacks da janela, para o ImGui encadear com eles.
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330");
    bool tabWas = false;
    int language = 0;
    auto tr = [&language](const char* pt, const char* en) -> const char* {
        return language == 1 ? en : pt;
    };

    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
            glfwSetWindowShouldClose(window, true);
        const double currentFrame = glfwGetTime();
        float deltaTime = static_cast<float>(currentFrame - lastFrame);
        lastFrame = currentFrame;
        if (deltaTime > 0.1f) deltaTime = 0.1f;
        const bool tab = glfwGetKey(window, GLFW_KEY_TAB) == GLFW_PRESS;
        if (tab && !tabWas) {
            menuMode = !menuMode;
            glfwSetInputMode(window, GLFW_CURSOR, menuMode ? GLFW_CURSOR_NORMAL : GLFW_CURSOR_DISABLED);
        }
        tabWas = tab;

//Menu 
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(10.0f, ImGui::GetIO().DisplaySize.y - 10.0f), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
        ImGui::Begin(tr("Controles###Controles", "Controls###Controles"), nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove);
        const char* languages[] = {"Portugues (Brasil)", "English"};
        ImGui::Combo(tr("Idioma###language", "Language###language"), &language, languages, 2);
        ImGui::TextDisabled(tr("TAB: liberar/prender o mouse", "TAB: toggle mouse capture"));
 // sa e spin so valem na horaa de soltar o slider (reiniciam o disco).
              ImGui::SliderFloat(tr("Massa###Massa", "Mass###Massa"), &uiMass, 0.5f, 3.0f, "%.3f", ImGuiSliderFlags_NoInput);
        bool applyDisk = ImGui::IsItemDeactivatedAfterEdit();

        ImGui::SliderFloat(tr("Spin###Spin", "Spin###Spin"), &dimensionlessSpin, 0.0f, 0.99f, "%.3f", ImGuiSliderFlags_NoInput);
        applyDisk |= ImGui::IsItemDeactivatedAfterEdit();

        if (stellarStage == 2) ImGui::SliderInt(tr("Particulas orbitais###Particulas orbitais", "Orbital particles###Particulas orbitais"), &activeN, 0, N, "%d", ImGuiSliderFlags_NoInput);
        else {
            if (stellarStage == 1) ImGui::BeginDisabled();
            ImGui::SliderInt(tr("Particulas estelares (SPH 3D)###Particulas estelares (SPH 3D)", "Stellar particles (3D SPH)###Particulas estelares (SPH 3D)"), &stellarParticles, 16, 512, "%d", ImGuiSliderFlags_NoInput);
            if (stellarStage == 1) ImGui::EndDisabled();
            if(stellarStage==0){ ImGui::SliderScalar(tr("Campo inicial (T)###Campo inicial (T)", "Initial magnetic field (T)###Campo inicial (T)"), ImGuiDataType_Double, &hydro.field, &minField, &maxField, "%.3g", ImGuiSliderFlags_NoInput); ImGui::SliderScalar(tr("Turbulencia inicial###Turbulencia inicial", "Initial turbulence###Turbulencia inicial"), ImGuiDataType_Double, &hydro.turbulence, &minTurb, &maxTurb, "%.2f", ImGuiSliderFlags_NoInput); }
        }
        ImGui::SliderInt(tr("Poeira###Poeira", "Dust###Poeira"), &activeDust, 0, DUST_COUNT, "%d", ImGuiSliderFlags_NoInput);
        ImGui::SliderFloat(tr("Velocidade###Velocidade", "Speed###Velocidade"), &timeScale, 0.0f, 3.0f, "%.3f", ImGuiSliderFlags_NoInput);
        ImGui::SliderFloat(tr("Bloom###Bloom", "Bloom###Bloom"), &bloomStrength, 0.0f, 3.0f, "%.3f", ImGuiSliderFlags_NoInput);
        ImGui::Separator();
        ImGui::Text(tr("Evolucao estelar", "Stellar evolution"));
        const char* stages[] = {tr("Estrela", "Main-sequence star"), tr("Supernova", "Supernova"), tr("Buraco negro", "Black hole"), tr("Ana branca", "White dwarf"), tr("Estrela de neutrons", "Neutron star"), tr("Colapso gravitacional", "Gravitational collapse"), tr("Formacao da estrela de neutrons", "Neutron star formation"), tr("Nebulosa", "Nebula"), tr("Protoestrela", "Protostar"), tr("Gigante vermelha", "Red giant"), tr("Supergigante", "Supergiant"), tr("Nebulosa planetaria", "Planetary nebula")};
        ImGui::Text(tr("Estado: %s", "Stage: %s"), stages[stellarStage]);
        ImGui::Checkbox(tr("Evolucao automatica###Evolucao automatica", "Automatic evolution###Evolucao automatica"), &autoLife);
        if (stellarStage == 0 || stellarStage >= 7) {
            float duration = stellarStage == 0 ? 30.0f : stellarStage == 7 ? 8.0f : stellarStage == 8 ? 8.0f : stellarStage == 11 ? 12.0f : 10.0f;
            ImGui::ProgressBar(std::clamp(lifeAge/duration,0.0f,1.0f));
            if (ImGui::Button(tr("Avancar etapa###Avancar etapa", "Advance stage###Avancar etapa"))) lifeAge = duration;
        }
        if (stellarStage == 7) {
            ImGui::SliderFloat(tr("Massa inicial (Sol)###Massa inicial (Sol)", "Initial mass (solar masses)###Massa inicial (Sol)"), &stellarMass, 0.1f, 100.0f, "%.2f", ImGuiSliderFlags_NoInput);
            ImGui::SliderFloat(tr("Massa final do nucleo (Sol)###Massa final do nucleo (Sol)", "Final core mass (solar masses)###Massa final do nucleo (Sol)"), &coreMass, 0.1f, stellarMass, "%.2f", ImGuiSliderFlags_NoInput);
            coreMass = std::min(coreMass,stellarMass);
        }
        if (stellarStage == 1 && supernova.active) {
            ImGui::Text(tr("Hidro: %.2f s | Energia nuclear: %.2e J", "Hydro: %.2f s | Nuclear energy: %.2e J"), hydro.elapsed, hydro.nuclearEnergy);
            ImGui::Text(tr("Idade: %.1f dias | Ejecta: %.2f Sol", "Age: %.1f days | Ejecta: %.2f solar masses"), supernova.days, supernova.ejectaMass);
            ImGui::Text(tr("Luminosidade: %.2e W", "Luminosity: %.2e W"), supernova.luminosity);
        }
        if (stellarStage != 2) {
            ImGui::Separator(); ImGui::Text(tr("Composicao e plasma", "Composition and plasma"));
            if (stellarStage == 1 || (stellarStage == 5 && collapseFromExplosion)) {
                for(int i=0;i<Supernova::Count;++i){double m=0;for(const auto& c:hydro.cells)m+=hydro.dm*c.x[i]/StellarHydro::ms;ImGui::Text(tr("%s: %.3f Sol", "%s: %.3f solar masses"),Supernova::names[i],m);}
                double B=0,rho=0,T=0;for(const auto& c:hydro.cells){B+=c.B.norm();rho+=c.rho;T+=c.T;}double n=std::max(1.0,double(hydro.cells.size()));
                ImGui::Text(tr("Campo B medio: %.3e T | Densidade: %.3e kg/m3", "Mean B field: %.3e T | Density: %.3e kg/m3"),B/n,rho/n);
                ImGui::Text(tr("Temperatura plasma: %.3e K", "Plasma temperature: %.3e K"),T/n);
            } else if(stellarStage==4 || stellarStage==5 || stellarStage==6) {
                ImGui::TextUnformatted(tr("Materia nuclear densa; composicao nao resolvida.", "Dense nuclear matter; composition unresolved."));
            } else if(stellarStage==3) {
                ImGui::TextUnformatted(tr("Modelo aproximado: carbono e oxigenio; eletrons degenerados.", "Approximate model: carbon and oxygen; degenerate electrons."));
            } else {
                ImGui::Text(tr("H: %.3f Sol | He: %.3f Sol", "H: %.3f solar masses | He: %.3f solar masses"),stellarMass*.70f,stellarMass*.28f);
                ImGui::Text(tr("Metais: %.3f Sol (composicao inicial estimada)", "Metals: %.3f solar masses (estimated initial composition)"),stellarMass*.02f);
                ImGui::Text(tr("Temperatura superficial: %.0f K", "Surface temperature: %.0f K"),stellarTemperature);
            }
        }
        if (stellarStage == 6) ImGui::ProgressBar(std::clamp(neutronAge/5.0f,0.0f,1.0f));
        if (stellarStage == 4 || stellarStage == 6) {
            ImGui::Text(tr("Raio final ilustrativo: 12 km", "Illustrative final radius: 12 km"));
            ImGui::Text(tr("Neutrinos: emissao inicial, invisivel em luz optica", "Neutrinos: initial emission, invisible in optical light"));
            ImGui::Checkbox(tr("Feixes de pulsar (falsa cor)###Feixes de pulsar (falsa cor)", "Pulsar beams (false color)###Feixes de pulsar (falsa cor)"), &pulsarBeams);
            ImGui::SliderFloat(tr("Rotacao visual (Hz)###Rotacao visual (Hz)", "Visual rotation (Hz)###Rotacao visual (Hz)"), &pulsarRate, 0.1f, 3.0f, "%.2f", ImGuiSliderFlags_NoInput);
            ImGui::SliderFloat(tr("Inclinacao magnetica (graus)###Inclinacao magnetica (graus)", "Magnetic tilt (degrees)###Inclinacao magnetica (graus)"), &pulsarTilt, 0.0f, 90.0f, "%.1f", ImGuiSliderFlags_NoInput);
            ImGui::SliderFloat(tr("Abertura do feixe (graus)###Abertura do feixe (graus)", "Beam opening (degrees)###Abertura do feixe (graus)"), &pulsarOpening, 3.0f, 25.0f, "%.1f", ImGuiSliderFlags_NoInput);
            ImGui::SliderFloat(tr("Intensidade visual###Intensidade visual", "Visual intensity###Intensidade visual"), &pulsarIntensity, 0.0f, 8.0f, "%.2f", ImGuiSliderFlags_NoInput);
        }
        if (stellarStage == 2) ImGui::Checkbox(tr("Materia em acrecao (opcional)###Materia em acrecao (opcional)", "Accreting matter (optional)###Materia em acrecao (opcional)"), &accretionDisk);
        if (stellarStage == 5) ImGui::ProgressBar(std::clamp(collapseAge/6.0f,0.0f,1.0f));
        if (stellarStage == 0) {
            ImGui::SliderFloat(tr("Massa estelar (Sol)###Massa estelar (Sol)", "Stellar mass (solar masses)###Massa estelar (Sol)"), &stellarMass, 0.1f, 100.0f, "%.2f", ImGuiSliderFlags_NoInput);
            ImGui::SliderFloat(tr("Raio estelar (Sol)###Raio estelar (Sol)", "Stellar radius (solar radii)###Raio estelar (Sol)"), &stellarRadius, 0.0000001f, 1000.0f, "%.8f", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_NoInput);
            ImGui::SliderFloat(tr("Temperatura (K)###Temperatura (K)", "Temperature (K)###Temperatura (K)"), &stellarTemperature, 2000.0f, 50000.0f, "%.0f", ImGuiSliderFlags_NoInput);
            ImGui::SliderFloat(tr("Massa do nucleo (Sol)###Massa do nucleo (Sol)", "Core mass (solar masses)###Massa do nucleo (Sol)"), &coreMass, 0.1f, stellarMass, "%.2f", ImGuiSliderFlags_NoInput);
            coreMass = std::min(coreMass, stellarMass);
            ImGui::Text(tr("Raio Schwarzschild: %.3f km", "Schwarzschild radius: %.3f km"), 2.953f*stellarMass);
            ImGui::Text(tr("Luminosidade (Sol): %.3g", "Luminosity (solar units): %.3g"), stellarRadius*stellarRadius*std::pow(stellarTemperature/5772.0f,4.0f));
            if (ImGui::Button(tr("Esgotar combustivel###Esgotar combustivel", "Exhaust fuel###Esgotar combustivel"))) lifeAge = 30.0f;
        }
        if (ImGui::Button(tr("Reiniciar estrela###Reiniciar estrela", "Reset star###Reiniciar estrela"))) {
            supernova.active = false; neutronAge = 0; pulsarBeams = true; pulsarPhase = 0.0f; stellarStage = 7; lifeAge = 0; collapseAge = 0; explosionAge = 0; fuelExhausted = false;
            stellarMass = 15; stellarRadius = 6; stellarTemperature = 18000; coreMass = 1.8f;
        }
        ImGui::SameLine();
        if (ImGui::Button(tr("Demonstrar colapso###Demonstrar colapso", "Demonstrate collapse###Demonstrar colapso")) && stellarStage != 2 && stellarStage != 5) { beginCollapse(stellarStage == 1); uiMass = 1.0f; dimensionlessSpin = 0.0f; applyDisk = true; }
        ImGui::End();
        if (autoLife && (stellarStage == 0 || stellarStage >= 7)) lifeAge += deltaTime*timeScale;
        if (stellarStage == 7 && lifeAge >= 8) { stellarStage=8; lifeAge=0; }
        if (stellarStage == 8 && lifeAge >= 8) {
            stellarStage=0; lifeAge=0;
            stellarRadius=std::pow(stellarMass,0.7f);
            stellarTemperature=std::clamp(5772.0f*std::pow(stellarMass,0.48f),2500.0f,50000.0f);
        }
        if (stellarStage == 0 && lifeAge >= 30) {
            initialRadius=stellarRadius; initialTemperature=stellarTemperature;
            stellarStage=stellarMass<8 ? 9 : 10; lifeAge=0;
        }
        if (stellarStage == 9 || stellarStage == 10) {
            float q=std::clamp(lifeAge/10.0f,0.0f,1.0f); q=q*q*(3-2*q);
            stellarRadius=initialRadius+( (stellarStage==9?100.0f:600.0f)-initialRadius)*q;
            stellarTemperature=initialTemperature+(3500.0f-initialTemperature)*q;
            if(lifeAge>=10) {
                lifeAge=0;
                if(stellarStage==9) stellarStage=11;
                else { stellarStage=0; fuelExhausted=true; }
            }
        }
        if(stellarStage==11 && lifeAge>=12) { stellarStage=3; lifeAge=0; }
        // Colapso direto pelo limite de Schwarzschild (modelo sem rotacao).
        if (stellarStage == 0 && stellarRadius*695700.0f <= 2.953f*stellarMass) {
            beginCollapse(false);
            uiMass = 1.0f; dimensionlessSpin = 0.0f; applyDisk = true;
        } else if (stellarStage == 0 && fuelExhausted) {
            fuelExhausted = false;
            if (stellarMass < 8.0f) stellarStage = 3;
            else {
                remnantStage = coreMass >= 2.5f ? 2 : 4;
                if (coreMass >= 5.0f) { beginCollapse(false); uiMass = 1.0f; dimensionlessSpin = 0.0f; applyDisk = true; }
                else { stellarStage = 1; explosionAge = 0; supernova.start(stellarMass, coreMass); hydro.start(stellarParticles, stellarMass, coreMass, stellarRadius, true); }
            }
        }
        if (stellarStage == 1) {
            explosionAge += deltaTime*timeScale;
            supernova.update(explosionAge*15.0);
            hydro.advance(deltaTime*timeScale*86400.0);
            if (!hydro.cells.empty()) {
                for (int j=0;j<3;++j) {
                    auto& z=supernova.zones[j]; z.fraction.fill(0); z.mass=0; z.velocity=z.temperature=z.density=0;
                    int count=0;
                    for (size_t k=0;k<hydro.cells.size();++k) {
                        if (hydro.cells[k].zone!=j) continue;
                        const auto& c=hydro.cells[k]; ++count; z.mass+=hydro.dm/StellarHydro::ms; z.velocity+=std::abs(c.v); z.temperature+=c.T; z.density+=c.rho;
                        for(int q=0;q<Supernova::Count;++q) z.fraction[q]+=c.x[q];
                    }
                    if(count) { z.velocity/=count; z.temperature/=count; z.density/=count; for(auto& x:z.fraction)x/=count; double ye=0; for(int q=0;q<Supernova::Count;++q)ye+=z.fraction[q]*Supernova::charge[q]/Supernova::atomicMass[q]; z.electrons=z.density*ye/1.660539e-27; }
                }
            }
            if (explosionAge >= 12.0f) {
                stellarStage = remnantStage == 4 ? 6 : remnantStage;
                neutronAge = 0.0f;
                if (stellarStage == 2) { beginCollapse(true); uiMass = 1.0f; dimensionlessSpin = 0.0f; applyDisk = true; }
            }
        }
        if (stellarStage == 6 || stellarStage == 4) {
            neutronAge += deltaTime*timeScale;
            pulsarPhase = std::fmod(pulsarPhase + 6.2831853f*pulsarRate*deltaTime*timeScale, 6.2831853f);
            if (stellarStage == 6 && neutronAge >= 5.0f) stellarStage = 4;
        }
        if (stellarStage == 5) {
            collapseAge += deltaTime * timeScale;
            if (collapseAge >= 6.0f) stellarStage = 2;
        }
        if (applyDisk) {
            hole = blackhole(uiMass, hole.getposition());
            rebuildDisk();
            glBindBuffer(GL_ARRAY_BUFFER, dustVBO);
            glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(dustVertices.size() * sizeof(DustVertex)), dustVertices.data());
            glDeleteTextures(1, &diskFluxTexture);
            diskFluxTexture = createNovikovThorneFluxTexture(512, dimensionlessSpin, diskOuterRadius / hole.getMass());
        }
        const float schwarzschildRadius = hole.scharwazis();

        dustSimulationTime += deltaTime * timeScale;
        if (!menuMode) camera.processKeyboard(window, deltaTime);
        for (int i = 0; i < activeN; ++i) {
            particle& p = particles[i];
            if (p.r > schwarzschildRadius)
                p.update(deltaTime * 100.0f * timeScale, hole.getMass(), schwarzschildRadius);
            if (p.r <= schwarzschildRadius || !std::isfinite(p.r))
                p = spawndiskpaerticule(diskTiltDegrees, rng, hole.getMass());
        }
        for (std::size_t i = 0; i < static_cast<std::size_t>(activeN); ++i) {
            DustVertex& vertex = dustVertices[DUST_COUNT + i];
            vertex.fixedPosition = particles[i].getposition(hole.getposition());
            vertex.phi = particles[i].phi;
        }
        glBindBuffer(GL_ARRAY_BUFFER, dustVBO);
        glBufferSubData(
            GL_ARRAY_BUFFER,
            static_cast<GLintptr>(DUST_COUNT * sizeof(DustVertex)),
            static_cast<GLsizeiptr>(N * sizeof(DustVertex)),
            &dustVertices[DUST_COUNT]
        );
        const glm::vec3 diskRadial(1.0f, 0.0f, 0.0f);
        const float diskTiltRadians = glm::radians(diskTiltDegrees);
        const glm::vec3 diskTangent = glm::normalize(glm::vec3(0.0f, -std::sin(diskTiltRadians), std::cos(diskTiltRadians)));
        const glm::vec3 diskNormal = glm::normalize(glm::cross(diskRadial, diskTangent));
        const glm::mat4 diskView = glm::lookAt(diskNormal * 30.0f, glm::vec3(0.0f), diskTangent);
        const glm::mat4 diskProjection = glm::ortho(-22.0f * hole.getMass(), 22.0f * hole.getMass(), -22.0f * hole.getMass(), 22.0f * hole.getMass(), 0.1f, 60.0f);
        glBindFramebuffer(GL_FRAMEBUFFER, diskDustFBO);
        glViewport(0, 0, diskDustMapSize, diskDustMapSize);
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glBlendFunc(GL_ONE, GL_ONE);
        glUseProgram(dustShaderProgram);
        glUniformMatrix4fv(glGetUniformLocation(dustShaderProgram, "view"), 1, GL_FALSE, glm::value_ptr(diskView));
        glUniformMatrix4fv(glGetUniformLocation(dustShaderProgram, "projection"), 1, GL_FALSE, glm::value_ptr(diskProjection));
        glUniform1f(glGetUniformLocation(dustShaderProgram, "simulationTime"), dustSimulationTime);
        glUniform3fv(glGetUniformLocation(dustShaderProgram, "diskCenter"), 1, glm::value_ptr(hole.getposition()));
        glUniform3fv(glGetUniformLocation(dustShaderProgram, "diskRadial"), 1, glm::value_ptr(diskRadial));
        glUniform3fv(glGetUniformLocation(dustShaderProgram, "diskTangent"), 1, glm::value_ptr(diskTangent));
        glUniform3fv(glGetUniformLocation(dustShaderProgram, "diskNormal"), 1, glm::value_ptr(diskNormal));
        glBindVertexArray(dustVAO);
        glDrawArrays(GL_POINTS, 0, activeDust);
        glDrawArrays(GL_POINTS, DUST_COUNT, activeN);
        glBindVertexArray(0);
        glDepthMask(GL_TRUE);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);

 //Renderizacao
        int width = 0, height = 0;
        glfwGetFramebufferSize(window, &width, &height);
        if (width <= 0 || height <= 0) { glfwSwapBuffers(window); continue; }
        const int newRaytraceWidth = std::max(width / 2, 1);
        const int newRaytraceHeight = std::max(height / 2, 1);
        const int newBloomWidth = std::max(newRaytraceWidth / 2, 1);
        const int newBloomHeight = std::max(newRaytraceHeight / 2, 1);
        if (newRaytraceWidth != sceneWidth || newRaytraceHeight != sceneHeight) {
            if (!resizeBloomBuffers(newRaytraceWidth, newRaytraceHeight, newBloomWidth, newBloomHeight, sceneFBO, sceneTexture, sceneRBO, pingpongFBO, pingpongColorbuffers)) {
                std::cerr << "Erro ao redimensionar framebuffers do Bloom\n";
                break;
            }
            sceneWidth = newRaytraceWidth;
            sceneHeight = newRaytraceHeight;
            bloomWidth = newBloomWidth;
            bloomHeight = newBloomHeight;
        }
        glBindFramebuffer(GL_FRAMEBUFFER, sceneFBO);
        glViewport(0, 0, sceneWidth, sceneHeight);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        const float     aspect     = static_cast<float>(width) / static_cast<float>(height);
        const glm::vec3 camPos     = camera.getposition();
        const glm::mat4 view       = camera.getViewMatrix();
        const glm::mat4 projection = glm::perspective(glm::radians(45.0f), aspect, 0.1f, 100.0f);
        const glm::mat4 viewInv    = glm::inverse(view);
        const glm::mat4 projInv    = glm::inverse(projection);

        glDisable(GL_DEPTH_TEST);
        glUseProgram(quadShaderProgram);
        const float displayRadius = stellarStage == 3 ? 0.8f : stellarStage == 4 ? 0.45f :
            std::clamp(3.0f*std::pow(stellarRadius/6.0f,0.28f),0.25f,10.0f);
        const float displayTemperature = stellarStage == 3 ? 12000.0f : stellarStage == 4 ? 50000.0f :
            stellarStage == 1 ? std::max(4500.0f,30000.0f*std::exp(-explosionAge*0.16f)) : stellarTemperature;
        const glm::vec3 color = stellarColor(displayTemperature);
        glUniform1i(glGetUniformLocation(quadShaderProgram, "accretionDisk"), accretionDisk ? 1 : 0);
        glUniform1f(glGetUniformLocation(quadShaderProgram, "collapseTemperature"), collapseTemperature);
        glUniform1f(glGetUniformLocation(quadShaderProgram, "collapseProgress"), std::clamp(collapseAge/6.0f,0.0f,1.0f));
        glUniform1f(glGetUniformLocation(quadShaderProgram, "collapseStartRadius"), collapseStartRadius);
        glUniform1i(glGetUniformLocation(quadShaderProgram, "collapseFromExplosion"), collapseFromExplosion ? 1 : 0);
        glUniform1i(glGetUniformLocation(quadShaderProgram, "stellarStage"), stellarStage);
        glUniform1f(glGetUniformLocation(quadShaderProgram, "lifeAge"), lifeAge);
        glUniform1f(glGetUniformLocation(quadShaderProgram, "neutronAge"), neutronAge);
        glUniform1i(glGetUniformLocation(quadShaderProgram, "pulsarBeams"), pulsarBeams ? 1 : 0);
        glUniform1f(glGetUniformLocation(quadShaderProgram, "pulsarPhase"), pulsarPhase);
        glUniform1f(glGetUniformLocation(quadShaderProgram, "pulsarTilt"), glm::radians(pulsarTilt));
        glUniform1f(glGetUniformLocation(quadShaderProgram, "pulsarOpening"), glm::radians(pulsarOpening));
        glUniform1f(glGetUniformLocation(quadShaderProgram, "pulsarIntensity"), pulsarIntensity);
        for(int i=0;i<3;++i) {
            const auto& z=supernova.zones[i];
            const std::string suffix="["+std::to_string(i)+"]";
            const glm::vec3 zoneColor=stellarColor(static_cast<float>(std::clamp(z.temperature,2000.0,50000.0)));
            glUniform3fv(glGetUniformLocation(quadShaderProgram,("ejectaColor"+suffix).c_str()),1,glm::value_ptr(zoneColor));
            glUniform1f(glGetUniformLocation(quadShaderProgram,("ejectaSpeed"+suffix).c_str()),static_cast<float>(z.velocity/5000000.0));
            glUniform1f(glGetUniformLocation(quadShaderProgram,("ejectaGlow"+suffix).c_str()),static_cast<float>(std::clamp(std::pow(z.temperature/6000.0,4.0)*z.mass/std::max(supernova.ejectaMass,.01),0.0,12.0)));
        }
        glUniform1f(glGetUniformLocation(quadShaderProgram, "stellarRadius"), displayRadius);
        glUniform1f(glGetUniformLocation(quadShaderProgram, "stellarAge"), explosionAge);
        glUniform1f(glGetUniformLocation(quadShaderProgram, "stellarTime"), dustSimulationTime);
        glUniform3fv(glGetUniformLocation(quadShaderProgram, "stellarColor"), 1, glm::value_ptr(color));
        glUniform1f(glGetUniformLocation(quadShaderProgram, "blackHoleMass"), hole.getMass());
        glUniform1f(glGetUniformLocation(quadShaderProgram, "spinParameter"), kerrSpin);
        glUniform1f(glGetUniformLocation(quadShaderProgram, "iscoRadius"), diskInnerRadius);
        glUniform1f(glGetUniformLocation(quadShaderProgram, "diskOuterRadius"), diskOuterRadius);
        glUniform1f(glGetUniformLocation(quadShaderProgram, "diskMapExtent"), 22.0f * hole.getMass());
        glUniform1f(glGetUniformLocation(quadShaderProgram, "diskTemperatureScale"), 5600.0f);
        glUniform2f(glGetUniformLocation(quadShaderProgram, "screenSize"), static_cast<float>(sceneWidth), static_cast<float>(sceneHeight));
        glUniform3fv(glGetUniformLocation(quadShaderProgram, "cameraPosition"), 1, glm::value_ptr(camPos));
        glUniform3fv(glGetUniformLocation(quadShaderProgram, "blackHolePosition"), 1, glm::value_ptr(hole.getposition()));
        glUniformMatrix4fv(glGetUniformLocation(quadShaderProgram, "viewInverse"), 1, GL_FALSE, glm::value_ptr(viewInv));
        glUniformMatrix4fv(glGetUniformLocation(quadShaderProgram, "projInverse"), 1, GL_FALSE, glm::value_ptr(projInv));
        glUniform3fv(glGetUniformLocation(quadShaderProgram, "diskNormal"), 1, glm::value_ptr(diskNormal));
        glUniform3fv(glGetUniformLocation(quadShaderProgram, "diskRadial"), 1, glm::value_ptr(diskRadial));
        glUniform3fv(glGetUniformLocation(quadShaderProgram, "diskTangent"), 1, glm::value_ptr(diskTangent));
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, hdrTexture);
        glUniform1i(glGetUniformLocation(quadShaderProgram, "hdrMap"), 0);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, diskDustTexture);
        glUniform1i(glGetUniformLocation(quadShaderProgram, "diskDustMap"), 1);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_1D, diskFluxTexture);
        glUniform1i(glGetUniformLocation(quadShaderProgram, "diskFluxMap"), 2);
        glBindVertexArray(quadVAO);
        glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);
        glActiveTexture(GL_TEXTURE0);
        glEnable(GL_DEPTH_TEST);

        glBindFramebuffer(GL_FRAMEBUFFER, pingpongFBO[0]);
        glViewport(0, 0, bloomWidth, bloomHeight);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        glUseProgram(bloomShaderProgram);
        glUniform1i(glGetUniformLocation(bloomShaderProgram, "image"), 0);
        glUniform1i(glGetUniformLocation(bloomShaderProgram, "mode"), 0);
        glUniform1f(glGetUniformLocation(bloomShaderProgram, "threshold"), 0.85f);
        glUniform2f(glGetUniformLocation(bloomShaderProgram, "texelSize"), 1.0f / static_cast<float>(bloomWidth), 1.0f / static_cast<float>(bloomHeight));
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, sceneTexture);
        glBindVertexArray(quadVAO);
        glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);

        glUniform1i(glGetUniformLocation(bloomShaderProgram, "mode"), 1);
        bool horizontal = true;
        for (int i = 0; i < 10; ++i) {
            glBindFramebuffer(GL_FRAMEBUFFER, pingpongFBO[horizontal ? 1 : 0]);
            glUniform1i(glGetUniformLocation(bloomShaderProgram, "horizontal"), horizontal ? 1 : 0);
            glBindTexture(GL_TEXTURE_2D, pingpongColorbuffers[horizontal ? 0 : 1]);
            glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);
            horizontal = !horizontal;
        }

        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, width, height);
        glUseProgram(bloomCompositeProgram);
        glUniform1i(glGetUniformLocation(bloomCompositeProgram, "scene"), 0);
        glUniform1i(glGetUniformLocation(bloomCompositeProgram, "bloom"), 1);
        glUniform1f(glGetUniformLocation(bloomCompositeProgram, "bloomStrength"), bloomStrength);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, sceneTexture);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, pingpongColorbuffers[0]);
        glBindVertexArray(quadVAO);
        glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);
        glBindVertexArray(0);
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }
    glDeleteProgram(quadShaderProgram);
    glDeleteProgram(dustShaderProgram);
    glDeleteVertexArrays(1, &dustVAO);
    glDeleteBuffers(1, &dustVBO);
    glDeleteProgram(bloomShaderProgram);
    glDeleteProgram(bloomCompositeProgram);
    glDeleteFramebuffers(1, &sceneFBO);
    glDeleteFramebuffers(2, pingpongFBO);
    glDeleteTextures(1, &sceneTexture);
    glDeleteTextures(2, pingpongColorbuffers);
    glDeleteFramebuffers(1, &diskDustFBO);
    glDeleteTextures(1, &diskDustTexture);
    glDeleteTextures(1, &diskFluxTexture);
    glDeleteRenderbuffers(1, &sceneRBO);
    glDeleteTextures(1, &hdrTexture);
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}