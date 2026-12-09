#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <iostream>
#include "camera.h"
#include "shader.h"
#include "perlin.h"
#include "stb_image_write.h"
#include <string>
#include <ctime>
#include "erosion.h"
#include<vector>
#include <random>
#include "hud.h"
#include <cstdio>

float randomFloat(float min, float max) {
    static std::mt19937 gen(std::random_device{}());
    std::uniform_real_distribution<float> dist(min, max);
    return dist(gen);
}

enum QualityPreset{
    SD,
    HD,
    UHD
};
std::vector<std::pair<int,int>> Resolution = {{600,800},{720,1280},{1080,1920}};

QualityPreset preset = QualityPreset::UHD;

int WINDOW_HEIGHT = Resolution[preset].first;
int WINDOW_WIDTH = Resolution[preset].second;

int GRID_SIZE = 256;

float PERLIN_FREQ = 0.014f;     
float PERLIN_INTENSITY = 34.0f; 
float BASE_HEIGHT = 12.0f;      
int PERLIN_OCTAVES = 5;

// Camera placed 3 units back along +Z, looking toward -Z (default Yaw = -90.0f)
// Above the corner (or center), pitched down at -35 degrees
Camera camera(glm::vec3(20.0f, 68.0f, 235.0f), glm::vec3(0.0f, 1.0f, 0.0f), -52.0f, -16.0f);

float lastX = WINDOW_WIDTH / 2.0f;
float lastY = WINDOW_HEIGHT / 2.0f;
bool firstMouse = true;

float deltaTime = 0.0f;
float lastFrame = 0.0f;

void framebuffer_size_callback(GLFWwindow* window, int width, int height);
void mouse_callback(GLFWwindow* window, double xposIn, double yposIn);
void scroll_callback(GLFWwindow* window, double xoffset, double yoffset);
void processInput(GLFWwindow* window);
void saveScreenshot(GLFWwindow* window);

bool wireframe = false;
bool zKeyWasPressed = false;
bool pKeyWasPressed = false;
bool eKeyWasPressed = false;
bool takeScreenshot = false;
int terrain = 0; //0->Live Replay, 1->Thermal+Hydraulic, 2->Hydraulic Only, 3->Default

bool paused = false;
bool spaceKeyWasPressed = false;
bool rKeyWasPressed = false;
bool upKeyWasPressed = false;
bool downKeyWasPressed = false;
float stepsPerSecond = 25000.0f;
float stepAccumulator = 0.0f;
bool resetRequested = false;

bool showControls = true;
bool hKeyWasPressed = false;
const float BASE_STEPS_PER_SEC = 25000.0f;

void recomputeNormals(std::vector<glm::vec3>& verts, const std::vector<glm::ivec3>& indices) {
    for (size_t i = 1; i < verts.size(); i += 2) {
        verts[i] = glm::vec3(0.0f);
    }
    for (const auto& v : indices) {
        glm::vec3 e1 = verts[2 * v.y] - verts[2 * v.x];
        glm::vec3 e2 = verts[2 * v.z] - verts[2 * v.x];
        glm::vec3 normal = glm::normalize(glm::cross(e1, e2));
        verts[2 * v.x + 1] += normal;
        verts[2 * v.y + 1] += normal;
        verts[2 * v.z + 1] += normal;
    }
    for (size_t i = 1; i < verts.size(); i += 2) {
        if (glm::length(verts[i]) > 1e-6f) {
            verts[i] = glm::normalize(verts[i]);
        }
    }
}

int main() {
    // 1. Initialize GLFW
    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE,GLFW_OPENGL_CORE_PROFILE);

    // 2. Create Window
    GLFWwindow* window = glfwCreateWindow(WINDOW_WIDTH, WINDOW_HEIGHT, "LearnOpenGL", NULL, NULL);
    if (window == NULL) {
        std::cout << "Failed to create GLFW window" << std::endl;
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);
    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);
    glfwSetCursorPosCallback(window, mouse_callback);
    glfwSetScrollCallback(window, scroll_callback);
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED); // Captures & hides cursor for FPS look

    // 3. Initialize GLAD
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::cout << "Failed to initialize GLAD" << std::endl;
        return -1;
    }

    // 4 corners centered at (0.0f, 0.0f, 0.0f) with width 1.0 and height 1.0
    std::vector<glm::vec3> vertices;

    PerlinNoise2D perlin = PerlinNoise2D();
    float scaleFactor = 2.0f * (1.0f - std::pow(0.5f, PERLIN_OCTAVES));
    float center = GRID_SIZE * 0.5f;

    for (int x = 0; x < GRID_SIZE; x++) {
        for (int z = 0; z < GRID_SIZE; z++) {
            float raw = 0.0f;
            for (int octave = 0; octave < PERLIN_OCTAVES; octave++) {
                float freq = std::pow(2.0f, octave) * PERLIN_FREQ;
                float amp  = 1.0f / std::pow(2.0f, octave);
                float n = perlin.evaluate(freq * x, freq * z);
                // Ridge-fold octave 0 slightly for sharper mountain crests
                if (octave == 0) n = 1.0f - 2.0f * std::abs(n);
                raw += n * amp;
            }
            float hNorm = raw / scaleFactor; // roughly in [-1, 1]

            // Radial envelope: 1.0 at center (huge main peak), tapering to ~0.35 (smaller foothills)
            float dx = (x - center) / center;
            float dz = (z - center) / center;
            float distSq = dx * dx + dz * dz;
            float rangeMask = 0.35f + 0.65f * std::exp(-2.2f * distSq);

            // Raise positive peaks slightly (pow) to carve broader valleys between mountains
            float shaped = (hNorm > 0.0f) ? std::pow(hNorm, 1.25f) : (0.5f * hNorm);
            float finalY = BASE_HEIGHT + std::max(0.0f, (shaped + 0.35f) * rangeMask) * PERLIN_INTENSITY;

            vertices.push_back(glm::vec3((float)x, finalY, (float)z));
            vertices.push_back(glm::vec3(0.0f));
        }
    }

    // PerlinNoise2D perlin = PerlinNoise2D();
    // for(float x=0.0f; x<GRID_SIZE; x++){
    //     for(float z=0.0f; z<GRID_SIZE; z++){
    //         float height = 0.0f;
    //         for(int octave=0; octave<PERLIN_OCTAVES; octave++){
    //             height += (perlin.evaluate(std::pow(2,octave)*PERLIN_FREQ*x,std::pow(2,octave)*PERLIN_FREQ*z))/(std::pow(2,octave));
    //         }
    //         float scaleFactor = 2*(1-pow(0.5f,PERLIN_OCTAVES));
    //         vertices.push_back(glm::vec3(x,BASE_HEIGHT+(height/scaleFactor)*PERLIN_INTENSITY,z));
    //         vertices.push_back(glm::vec3(0.0f));
    //     }
    // }

    // //Testing the droplet movement on a Bent Plane
    // for(float x=0; x<GRID_SIZE; x++){
    //     for(float z=0; z<GRID_SIZE; z++){
    //         vertices.push_back(glm::vec3(x,(x <= 100.0f) ? (30.0f - 0.3f * x) : 0.0f,z));
    //         vertices.push_back(glm::vec3(0.0f));
    //     }
    // }

    // Keep clean copies BEFORE eroding
    std::vector<glm::vec3> unerroded_vertices = vertices;
    std::vector<glm::vec3> playback_vertices = vertices;

    // Record Hydraulic + Thermal Erosion to binary bake file
    std::vector<HydraulicStepRecord> hydraulicLog;
    std::vector<std::vector<ThermalDeltaRecord>> thermalLog;

    DropletErosion erode(vertices, GRID_SIZE);
    erode.simulateDroplets(60000, &hydraulicLog);
    erode.updateHeights(vertices);

    std::vector<glm::vec3> non_thermal_vertices = vertices;

    ThermalErosion thermal_erode(vertices, GRID_SIZE, 32.0f);
    thermal_erode.simulate(35, &thermalLog);
    thermal_erode.updateHeights(vertices);

    saveErosionBake("terrain_bake.erode", GRID_SIZE, erode.BRUSH_RADIUS, hydraulicLog, thermalLog);

    // Initialize Replay Player
    ErosionPlayer player(playback_vertices, GRID_SIZE);
    player.loadBake("terrain_bake.erode");

    std::vector<glm::ivec3> indices;
    auto index = [](int x, int z) {
        return GRID_SIZE * x + z;
    };

    for (int x = 0; x < GRID_SIZE - 1; x++) {
        for (int z = 0; z < GRID_SIZE - 1; z++) {
            int curr   = index(x, z);
            int right  = index(x + 1, z);
            int diag   = index(x + 1, z + 1);
            int bottom = index(x, z + 1);

            indices.push_back(glm::ivec3(curr, bottom, right));
            indices.push_back(glm::ivec3(right, bottom, diag));
        }
    }

    // Compute initial normals for all 4 meshes
    recomputeNormals(vertices, indices);
    recomputeNormals(unerroded_vertices, indices);
    recomputeNormals(non_thermal_vertices, indices);
    recomputeNormals(playback_vertices, indices);

    //Erroded Mesh
    unsigned int vao,vbo,ibo;
    glGenBuffers(1, &vbo);
    glGenBuffers(1, &ibo);
    glGenVertexArrays(1, &vao);

    glBindVertexArray(vao);

    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, vertices.size()*sizeof(glm::vec3), vertices.data(), GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size()*sizeof(glm::ivec3), indices.data(), GL_STATIC_DRAW);

    glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,2*sizeof(glm::vec3),(void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,2*sizeof(glm::vec3),(void*)sizeof(glm::vec3));
    glEnableVertexAttribArray(1);

    glBindVertexArray(0);

    //Unerroded Mesh
    unsigned int vao2,vbo2,ibo2;
    glGenBuffers(1, &vbo2);
    glGenBuffers(1, &ibo2);
    glGenVertexArrays(1, &vao2);

    glBindVertexArray(vao2);

    glBindBuffer(GL_ARRAY_BUFFER, vbo2);
    glBufferData(GL_ARRAY_BUFFER, unerroded_vertices.size()*sizeof(glm::vec3), unerroded_vertices.data(), GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo2);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size()*sizeof(glm::ivec3), indices.data(), GL_STATIC_DRAW);

    glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,2*sizeof(glm::vec3),(void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,2*sizeof(glm::vec3),(void*)sizeof(glm::vec3));
    glEnableVertexAttribArray(1);

    glBindVertexArray(0);

    //Non Thermal Mesh
    unsigned int vao3,vbo3,ibo3;
    glGenBuffers(1, &vbo3);
    glGenBuffers(1, &ibo3);
    glGenVertexArrays(1, &vao3);

    glBindVertexArray(vao3);

    glBindBuffer(GL_ARRAY_BUFFER, vbo3);
    glBufferData(GL_ARRAY_BUFFER, non_thermal_vertices.size()*sizeof(glm::vec3), non_thermal_vertices.data(), GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo3);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size()*sizeof(glm::ivec3), indices.data(), GL_STATIC_DRAW);

    glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,2*sizeof(glm::vec3),(void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,2*sizeof(glm::vec3),(void*)sizeof(glm::vec3));
    glEnableVertexAttribArray(1);

    glBindVertexArray(0);

    unsigned int vao4, vbo4, ibo4;
    glGenBuffers(1, &vbo4);
    glGenBuffers(1, &ibo4);
    glGenVertexArrays(1, &vao4);

    glBindVertexArray(vao4);

    glBindBuffer(GL_ARRAY_BUFFER, vbo4);
    glBufferData(GL_ARRAY_BUFFER, playback_vertices.size() * sizeof(glm::vec3), playback_vertices.data(), GL_DYNAMIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo4);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(glm::ivec3), indices.data(), GL_STATIC_DRAW);

    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 2 * sizeof(glm::vec3), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 2 * sizeof(glm::vec3), (void*)sizeof(glm::vec3));
    glEnableVertexAttribArray(1);

    glBindVertexArray(0);

    Shader shader = Shader("src\\shader.vs", "src\\shader.fs", true);
    shader.use();

    HudRenderer hud;
    hud.init();

    // 4. Main Loop
    lastFrame = static_cast<float>(glfwGetTime());

    glEnable(GL_DEPTH_TEST);

    unsigned int meshes[] = {vao4, vao, vao3, vao2};
    // 4. Main Loop
    while (!glfwWindowShouldClose(window)) {
        float currentFrame = static_cast<float>(glfwGetTime());
        deltaTime = currentFrame - lastFrame;
        lastFrame = currentFrame;

        glfwPollEvents();
        processInput(window);

        // Handle replay reset (R key)
        if (resetRequested) {
            player.reset();
            stepAccumulator = 0.0f;
            player.applyToVertices(playback_vertices);
            recomputeNormals(playback_vertices, indices);
            glBindBuffer(GL_ARRAY_BUFFER, vbo4);
            glBufferSubData(GL_ARRAY_BUFFER, 0, playback_vertices.size() * sizeof(glm::vec3), playback_vertices.data());
            resetRequested = false;
        }

        // Advance replay when viewing mode 0 (vao4)
        if (terrain == 0 && !paused && !player.isFinished()) {
            stepAccumulator += stepsPerSecond * deltaTime;
            size_t stepsToRun = static_cast<size_t>(stepAccumulator);
            if (stepsToRun > 0) {
                stepAccumulator -= static_cast<float>(stepsToRun);
                if (player.advance(stepsToRun)) {
                    player.applyToVertices(playback_vertices);
                    recomputeNormals(playback_vertices, indices);
                    glBindBuffer(GL_ARRAY_BUFFER, vbo4);
                    glBufferSubData(GL_ARRAY_BUFFER, 0, playback_vertices.size() * sizeof(glm::vec3), playback_vertices.data());
                }
            }
        }

        shader.use();
        glm::mat4 projection = glm::perspective(
            glm::radians(camera.Zoom),
            (float)WINDOW_WIDTH / (float)WINDOW_HEIGHT,
            0.1f,
            1000.0f
        );
        glm::mat4 view = camera.GetViewMatrix();
        glm::mat4 model = glm::mat4(1.0f);

        shader.setMat4("projection", projection);
        shader.setMat4("view", view);
        shader.setMat4("model", model);
        shader.setVec3("viewPos", camera.Position);
        shader.setFloat("intensity", 1.0f);
        shader.setFloat("minHeight", BASE_HEIGHT);
        shader.setFloat("maxHeight", BASE_HEIGHT + 1.25f * PERLIN_INTENSITY);

        // Render Terrain
        glClearColor(0.1f, 0.1f, 0.15f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        glBindVertexArray(meshes[terrain]);
        glDrawElements(GL_TRIANGLES, indices.size() * 3, GL_UNSIGNED_INT, 0);

        // Render HUD Overlay
        int fbW, fbH;
        glfwGetFramebufferSize(window, &fbW, &fbH);

        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        if (wireframe) glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

        const char* modeNames[] = {
            "MODE: LIVE REPLAY",
            "MODE: HYDRAULIC + THERMAL",
            "MODE: HYDRAULIC ONLY",
            "MODE: RAW PERLIN"
        };

        // Top-left: Current terrain mode + live replay status/speed
        hud.drawRect(16.0f, 16.0f, 440.0f, (terrain == 0) ? 68.0f : 40.0f, glm::vec4(0.06f, 0.07f, 0.10f, 0.72f), fbW, fbH);
        hud.drawText(modeNames[terrain], 26.0f, 26.0f, 2.2f, glm::vec4(0.95f, 0.96f, 0.98f, 1.0f), fbW, fbH);

        if (terrain == 0) {
            char statusBuf[64];
            float speedMult = stepsPerSecond / BASE_STEPS_PER_SEC;
            if (player.isFinished()) {
                std::snprintf(statusBuf, sizeof(statusBuf), "SPEED: %.2fX  [RECORDING ENDED]", speedMult);
            } else if (paused) {
                std::snprintf(statusBuf, sizeof(statusBuf), "SPEED: %.2fX  [PAUSED]", speedMult);
            } else {
                std::snprintf(statusBuf, sizeof(statusBuf), "SPEED: %.2fX  [PLAYING]", speedMult);
            }
            glm::vec4 statusColor = player.isFinished()
                ? glm::vec4(0.45f, 0.92f, 0.58f, 1.0f)
                : glm::vec4(0.98f, 0.82f, 0.42f, 1.0f);
            hud.drawText(statusBuf, 26.0f, 54.0f, 2.0f, statusColor, fbW, fbH);
        }

        // Top-right: Controls legend (toggled with H)
        if (showControls) {
            float boxW = 360.0f;
            float boxX = static_cast<float>(fbW) - boxW - 16.0f;
            hud.drawRect(boxX, 16.0f, boxW, 210.0f, glm::vec4(0.06f, 0.07f, 0.10f, 0.72f), fbW, fbH);
            hud.drawText("CONTROLS [H: HIDE]",    boxX + 12.0f,  26.0f, 2.0f, glm::vec4(0.65f, 0.85f, 1.00f, 1.0f), fbW, fbH);
            hud.drawText("E        : SWITCH MODE",  boxX + 12.0f,  54.0f, 1.8f, glm::vec4(0.90f, 0.92f, 0.95f, 1.0f), fbW, fbH);
            hud.drawText("SPACE    : PAUSE/PLAY",   boxX + 12.0f,  78.0f, 1.8f, glm::vec4(0.90f, 0.92f, 0.95f, 1.0f), fbW, fbH);
            hud.drawText("UP/DOWN  : SPEED +/-",    boxX + 12.0f, 102.0f, 1.8f, glm::vec4(0.90f, 0.92f, 0.95f, 1.0f), fbW, fbH);
            hud.drawText("R        : RESET REPLAY", boxX + 12.0f, 126.0f, 1.8f, glm::vec4(0.90f, 0.92f, 0.95f, 1.0f), fbW, fbH);
            hud.drawText("Z        : WIREFRAME",    boxX + 12.0f, 150.0f, 1.8f, glm::vec4(0.90f, 0.92f, 0.95f, 1.0f), fbW, fbH);
            hud.drawText("P        : SCREENSHOT",   boxX + 12.0f, 174.0f, 1.8f, glm::vec4(0.90f, 0.92f, 0.95f, 1.0f), fbW, fbH);
            hud.drawText("WASD+MSE : FLY CAMERA",   boxX + 12.0f, 198.0f, 1.8f, glm::vec4(0.90f, 0.92f, 0.95f, 1.0f), fbW, fbH);
        } else {
            float boxW = 310.0f;
            float boxX = static_cast<float>(fbW) - boxW - 16.0f;
            hud.drawRect(boxX, 16.0f, boxW, 36.0f, glm::vec4(0.06f, 0.07f, 0.10f, 0.60f), fbW, fbH);
            hud.drawText("[H: SHOW CONTROLS]", boxX + 12.0f, 26.0f, 1.8f, glm::vec4(0.85f, 0.88f, 0.92f, 1.0f), fbW, fbH);
        }

        if (wireframe) glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
        glDisable(GL_BLEND);
        glEnable(GL_DEPTH_TEST);

        if (takeScreenshot) {
            saveScreenshot(window);
            takeScreenshot = false;
        }

        glfwSwapBuffers(window);
    }

    glDeleteVertexArrays(1, &vao);
    glDeleteBuffers(1, &vbo);
    glDeleteBuffers(1, &ibo);
    hud.cleanup();
    glfwTerminate();
    return 0;
}

void framebuffer_size_callback(GLFWwindow* window, int width, int height) {
    glViewport(0, 0, width, height);
}

void processInput(GLFWwindow* window) {
    bool rKeyIsPressed = (glfwGetKey(window, GLFW_KEY_R) == GLFW_PRESS);
    if (rKeyIsPressed && !rKeyWasPressed) {
        resetRequested = true;
    }
    rKeyWasPressed = rKeyIsPressed;

    bool hKeyIsPressed = (glfwGetKey(window, GLFW_KEY_H) == GLFW_PRESS);
    if (hKeyIsPressed && !hKeyWasPressed) {
        showControls = !showControls;
    }
    hKeyWasPressed = hKeyIsPressed;

    bool spaceKeyIsPressed = (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS);
    if (spaceKeyIsPressed && !spaceKeyWasPressed) {
        paused = !paused;
    }
    spaceKeyWasPressed = spaceKeyIsPressed;

    bool upKeyIsPressed = (glfwGetKey(window, GLFW_KEY_UP) == GLFW_PRESS);
    if (upKeyIsPressed && !upKeyWasPressed) {
        stepsPerSecond *= 1.5f;
    }
    upKeyWasPressed = upKeyIsPressed;

    bool downKeyIsPressed = (glfwGetKey(window, GLFW_KEY_DOWN) == GLFW_PRESS);
    if (downKeyIsPressed && !downKeyWasPressed) {
        stepsPerSecond = std::max(BASE_STEPS_PER_SEC / 8.0f, stepsPerSecond / 1.5f);
    }
    downKeyWasPressed = downKeyIsPressed;

    bool zKeyIsPressed = (glfwGetKey(window, GLFW_KEY_Z) == GLFW_PRESS);
    if (zKeyIsPressed && !zKeyWasPressed) {
        wireframe = !wireframe;
        glPolygonMode(GL_FRONT_AND_BACK, wireframe ? GL_LINE : GL_FILL);
    }
    zKeyWasPressed = zKeyIsPressed;

    bool eKeyIsPressed = (glfwGetKey(window, GLFW_KEY_E) == GLFW_PRESS);
    if (eKeyIsPressed && !eKeyWasPressed) {
        terrain++;
        terrain = terrain%4;
    }
    eKeyWasPressed = eKeyIsPressed;

    bool pKeyIsPressed = (glfwGetKey(window, GLFW_KEY_P) == GLFW_PRESS);
    if (pKeyIsPressed && !pKeyWasPressed) takeScreenshot = true;
    pKeyWasPressed = pKeyIsPressed;

    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);

    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS)
        camera.ProcessKeyboard(FORWARD, deltaTime);
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS)
        camera.ProcessKeyboard(BACKWARD, deltaTime);
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS)
        camera.ProcessKeyboard(LEFT, deltaTime);
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS)
        camera.ProcessKeyboard(RIGHT, deltaTime);
}

void mouse_callback(GLFWwindow* window, double xposIn, double yposIn) {
    float xpos = static_cast<float>(xposIn);
    float ypos = static_cast<float>(yposIn);

    if (firstMouse) {
        lastX = xpos;
        lastY = ypos;
        firstMouse = false;
    }

    float xoffset = xpos - lastX;
    float yoffset = lastY - ypos; // Reversed: screen y goes top-to-bottom, pitch goes bottom-to-top
    lastX = xpos;
    lastY = ypos;

    camera.ProcessMouseMovement(xoffset, yoffset);
}

void scroll_callback(GLFWwindow* window, double xoffset, double yoffset) {
    camera.ProcessMouseScroll(static_cast<float>(yoffset));
}

void saveScreenshot(GLFWwindow* window) {
    int w, h;
    glfwGetFramebufferSize(window, &w, &h); // real pixel size, not WINDOW_WIDTH/HEIGHT

    std::vector<unsigned char> pixels(w * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);    // avoids row padding skew for odd widths
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());

    char name[64];
    std::time_t t = std::time(nullptr);
    std::strftime(name, sizeof(name), "screenshot_%Y%m%d_%H%M%S.png", std::localtime(&t));

    stbi_flip_vertically_on_write(1);       // OpenGL origin is bottom-left
    if (stbi_write_png(name, w, h, 3, pixels.data(), w * 3))
        std::cout << "Saved " << name << std::endl;
    else
        std::cout << "Failed to save screenshot" << std::endl;
}