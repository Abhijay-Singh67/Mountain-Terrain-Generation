#ifndef EROSION_H
#define EROSION_H

#include <vector>
#include <cmath>
#include <algorithm>
#include <numeric>
#include <fstream>
#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <random>
#include <iostream>

#pragma pack(push, 1)
struct ErosionBakeHeader {
    uint32_t magic = 0x45524F44; // "EROD"
    uint32_t gridSize;
    uint32_t hydraulicStepCount;
    uint32_t thermalFrameCount;
    float brushRadius;
};

struct HydraulicStepRecord {
    uint32_t dropletId;
    float x;
    float z;
    float deltaSediment; // > 0 = deposit q at (x, z), < 0 = erode -q at (x, z)
};

struct ThermalDeltaRecord {
    uint32_t vertexIndex;
    float deltaY;
};
#pragma pack(pop)

struct BrushNode {
    int dx;
    int dz;
    float weight;
};

class DropletErosion {
private:
    std::vector<BrushNode> brushOffsets;

    void buildBrushTable() {
        brushOffsets.clear();
        int r = static_cast<int>(std::ceil(BRUSH_RADIUS));
        float weightSum = 0.0f;

        for (int dx = -r; dx <= r; ++dx) {
            for (int dz = -r; dz <= r; ++dz) {
                float d = std::sqrt(static_cast<float>(dx * dx + dz * dz));
                if (d < BRUSH_RADIUS) {
                    float w = BRUSH_RADIUS - d;
                    brushOffsets.push_back({dx, dz, w});
                    weightSum += w;
                }
            }
        }

        if (weightSum > 0.0f) {
            for (auto& node : brushOffsets) {
                node.weight /= weightSum;
            }
        }
    }

    bool validSamplingPosition(float x, float z) const {
        return x >= 0.0f && x < (GRID_SIZE - 1) &&
               z >= 0.0f && z < (GRID_SIZE - 1);
    }

    bool isInteriorPosition(float x, float z, float margin = 2.0f) const {
        return x > margin && x < (GRID_SIZE - 1.0f - margin) &&
               z > margin && z < (GRID_SIZE - 1.0f - margin);
    }

    float randomFloat(float min, float max) {
        static std::mt19937 gen(std::random_device{}());
        std::uniform_real_distribution<float> dist(min, max);
        return dist(gen);
    }

    float sampleHeight(float x, float z) const {
        int i = static_cast<int>(std::floor(x));
        int j = static_cast<int>(std::floor(z));
        float u = x - i;
        float v = z - j;
        return (1.0f - u) * (1.0f - v) * heights[GRID_SIZE * i + j]
             + u * (1.0f - v)          * heights[GRID_SIZE * (i + 1) + j]
             + (1.0f - u) * v          * heights[GRID_SIZE * i + (j + 1)]
             + u * v                   * heights[GRID_SIZE * (i + 1) + (j + 1)];
    }

    glm::vec3 sampleGradient(float x, float z) const {
        int i = static_cast<int>(std::floor(x));
        int j = static_cast<int>(std::floor(z));
        float u = x - i;
        float v = z - j;
        float dh_dx = (1.0f - v) * (heights[GRID_SIZE * (i + 1) + j] - heights[GRID_SIZE * i + j])
                    + v          * (heights[GRID_SIZE * (i + 1) + (j + 1)] - heights[GRID_SIZE * i + (j + 1)]);
        float dh_dz = (1.0f - u) * (heights[GRID_SIZE * i + (j + 1)] - heights[GRID_SIZE * i + j])
                    + u          * (heights[GRID_SIZE * (i + 1) + (j + 1)] - heights[GRID_SIZE * (i + 1) + j]);
        return glm::vec3(dh_dx, 0.0f, dh_dz);
    }

public:
    std::vector<float> heights;
    std::vector<float> heights_initial;
    int GRID_SIZE;
    float INERTIA = 0.08f;
    int DROP_AGE = 96;
    float SPEED = 1.0f;
    float WATER = 1.0f;
    float SEDIMENT = 0.0f;
    float Kc = 5.0f;
    float minSlope = 0.01f;
    float Kd = 0.2f;
    float Ke = 0.25f;
    float BRUSH_RADIUS = 3.0f;
    float g = 1.0f;
    float EVAPORATION_PER_STEP = 0.02f;
    float SPEED_EPSILON = 1e-4f;
    float WATER_MIN = 0.01f;

    DropletErosion(const std::vector<glm::vec3>& vertices, int gridSize)
        : GRID_SIZE(gridSize) {
        heights.reserve(GRID_SIZE * GRID_SIZE);
        for (size_t i = 0; i < vertices.size(); i += 2) {
            heights.push_back(vertices[i].y);
        }
        heights_initial = heights;
        buildBrushTable();
    }

    // Exposed so ErosionPlayer can reuse the exact same brush footprint
    void addSediment(float x, float z, float q) {
        int i = static_cast<int>(std::floor(x));
        int j = static_cast<int>(std::floor(z));
        float u = x - i;
        float v = z - j;
        heights[GRID_SIZE * i + j]             += (1.0f - u) * (1.0f - v) * q;
        heights[GRID_SIZE * (i + 1) + j]     += u * (1.0f - v) * q;
        heights[GRID_SIZE * i + (j + 1)]     += (1.0f - u) * v * q;
        heights[GRID_SIZE * (i + 1) + (j + 1)] += u * v * q;
    }

    float removeSediment(float x, float z, float q) {
        int i = static_cast<int>(std::floor(x));
        int j = static_cast<int>(std::floor(z));

        float totalRemoved = 0.0f;
        for (const auto& node : brushOffsets) {
            int tx = i + node.dx;
            int tz = j + node.dz;
            if (tx < 0 || tx >= GRID_SIZE || tz < 0 || tz >= GRID_SIZE) continue;

            int idx = GRID_SIZE * tx + tz;
            float available = std::max(0.0f, heights[idx]);
            float removed = std::min(available, q * node.weight);
            heights[idx] -= removed;
            totalRemoved += removed;
        }
        return totalRemoved;
    }

    // Optional log pointer: pass nullptr for normal simulation, or a vector to record steps
    void simulate(uint32_t dropletId = 0, std::vector<HydraulicStepRecord>* log = nullptr) {
        glm::vec3 pos(randomFloat(0.0f, GRID_SIZE - 1.001f), 0.0f, randomFloat(0.0f, GRID_SIZE - 1.001f));
        glm::vec3 dir(0.0f);
        float speed = SPEED;
        float water = WATER;
        float sediment = SEDIMENT;

        for (int age = 0; age < DROP_AGE; ++age) {
            if (!validSamplingPosition(pos.x, pos.z)) break;

            glm::vec3 grad = sampleGradient(pos.x, pos.z);
            glm::vec3 c = INERTIA * dir - (1.0f - INERTIA) * grad;
            if (glm::length(c) < 1e-6f) break;

            dir = glm::normalize(c);
            glm::vec3 nextPos = pos + dir;
            if (!validSamplingPosition(nextPos.x, nextPos.z)) break;

            float deltaH = sampleHeight(nextPos.x, nextPos.z) - sampleHeight(pos.x, pos.z);
            float cap = Kc * std::max(-deltaH, minSlope) * speed * water;

            if (deltaH > 0.0f) {
                float q = std::min(sediment, deltaH);
                if (q > 0.0f) {
                    addSediment(pos.x, pos.z, q);
                    sediment -= q;
                    if (log) log->push_back({dropletId, pos.x, pos.z, +q});
                }
            } else if (sediment > cap) {
                float q = Kd * (sediment - cap);
                if (q > 0.0f) {
                    addSediment(pos.x, pos.z, q);
                    sediment -= q;
                    if (log) log->push_back({dropletId, pos.x, pos.z, +q});
                }
            } else {
                float q = std::min(Ke * (cap - sediment), -deltaH);
                float removed = removeSediment(pos.x, pos.z, q);
                sediment += removed;
                if (log && removed > 0.0f) {
                    log->push_back({dropletId, pos.x, pos.z, -removed});
                }
            }

            speed = std::sqrt(std::max(0.0f, speed * speed - 2.0f * g * deltaH));
            water *= (1.0f - EVAPORATION_PER_STEP);

            pos = nextPos;
            if (speed < SPEED_EPSILON || water < WATER_MIN) break;
        }

        if (isInteriorPosition(pos.x, pos.z) && sediment > 0.0f) {
            addSediment(pos.x, pos.z, sediment);
            if (log) log->push_back({dropletId, pos.x, pos.z, +sediment});
        }
    }

    void simulateDroplets(int N, std::vector<HydraulicStepRecord>* log = nullptr) {
        for (int i = 0; i < N; ++i) {
            simulate(static_cast<uint32_t>(i), log);
        }
    }

    void updateHeights(std::vector<glm::vec3>& vertices) const {
        for (size_t i = 0; i < vertices.size(); i += 2) {
            vertices[i].y = heights[i / 2];
        }
    }

    void resetHeights(std::vector<glm::vec3>& vertices) {
        heights = heights_initial;
        updateHeights(vertices);
    }
};

class ThermalErosion {
private:
    float talusFromDegrees(float angleDegrees) const {
        constexpr float PI = 3.14159265358979323846f;
        return std::tan(angleDegrees * (PI / 180.0f));
    }

public:
    std::vector<float> heights;
    std::vector<float> heights_initial;
    float TALUS_THRESHOLD;
    float TALUS_ANGLE;
    int GRID_SIZE;
    float Ct = 0.35f;

    ThermalErosion(const std::vector<glm::vec3>& vertices, int gridSize, float talusAngle)
        : TALUS_ANGLE(talusAngle), GRID_SIZE(gridSize) {
        TALUS_THRESHOLD = talusFromDegrees(talusAngle);
        heights.reserve(GRID_SIZE * GRID_SIZE);
        for (size_t i = 0; i < vertices.size(); i += 2) {
            heights.push_back(vertices[i].y);
        }
        heights_initial = heights;
    }

    void simulate(int iterations, std::vector<std::vector<ThermalDeltaRecord>>* frameLog = nullptr) {
        std::vector<float> heights_copy = heights;
        const int dx[] = {-1, 0, 1};
        const int dz[] = {-1, 0, 1};

        for (int iter = 0; iter < iterations; ++iter) {
            heights_copy = heights;
            for (int x = 0; x < GRID_SIZE; ++x) {
                for (int z = 0; z < GRID_SIZE; ++z) {
                    float e_values[9] = {0.0f};
                    float e_max = 0.0f;
                    float e_sum = 0.0f;
                    float h_curr = heights[GRID_SIZE * x + z];

                    for (int i = 0; i < 3; ++i) {
                        for (int j = 0; j < 3; ++j) {
                            int x_new = x + dx[i];
                            int z_new = z + dz[j];
                            if (x_new == x && z_new == z) continue;
                            if (x_new < 0 || x_new >= GRID_SIZE || z_new < 0 || z_new >= GRID_SIZE) continue;

                            float delta_H = h_curr - heights[GRID_SIZE * x_new + z_new];
                            float d_k = (dx[i] != 0 && dz[j] != 0) ? 1.41421356f : 1.0f;
                            float e_k = std::max(0.0f, delta_H - TALUS_THRESHOLD * d_k);
                            e_values[3 * i + j] = e_k;
                            e_max = std::max(e_max, e_k);
                            e_sum += e_k;
                        }
                    }

                    if (e_sum <= 0.0f) continue;

                    float delta_M = std::min(Ct * e_max, h_curr);
                    heights_copy[GRID_SIZE * x + z] -= delta_M;

                    for (int i = 0; i < 3; ++i) {
                        for (int j = 0; j < 3; ++j) {
                            float e_k = e_values[3 * i + j];
                            if (e_k <= 0.0f) continue;
                            int x_new = x + dx[i];
                            int z_new = z + dz[j];
                            heights_copy[GRID_SIZE * x_new + z_new] += delta_M * (e_k / e_sum);
                        }
                    }
                }
            }

            if (frameLog) {
                std::vector<ThermalDeltaRecord> frameDeltas;
                for (uint32_t idx = 0; idx < heights.size(); ++idx) {
                    float diff = heights_copy[idx] - heights[idx];
                    if (std::abs(diff) > 1e-6f) {
                        frameDeltas.push_back({idx, diff});
                    }
                }
                frameLog->push_back(std::move(frameDeltas));
            }

            heights = heights_copy;
        }
    }

    void updateHeights(std::vector<glm::vec3>& vertices) const {
        for (size_t i = 0; i < vertices.size(); i += 2) {
            vertices[i].y = heights[i / 2];
        }
    }

    void resetHeights(std::vector<glm::vec3>& vertices) {
        heights = heights_initial;
        updateHeights(vertices);
    }
};

// Saves a full hydraulic + thermal simulation run to a binary file
inline bool saveErosionBake(
    const std::string& filepath,
    int gridSize,
    float brushRadius,
    const std::vector<HydraulicStepRecord>& hydraulicSteps,
    const std::vector<std::vector<ThermalDeltaRecord>>& thermalFrames
) {
    std::ofstream out(filepath, std::ios::binary);
    if (!out) return false;

    ErosionBakeHeader header;
    header.gridSize = static_cast<uint32_t>(gridSize);
    header.hydraulicStepCount = static_cast<uint32_t>(hydraulicSteps.size());
    header.thermalFrameCount = static_cast<uint32_t>(thermalFrames.size());
    header.brushRadius = brushRadius;

    out.write(reinterpret_cast<const char*>(&header), sizeof(header));
    if (!hydraulicSteps.empty()) {
        out.write(reinterpret_cast<const char*>(hydraulicSteps.data()),
                  hydraulicSteps.size() * sizeof(HydraulicStepRecord));
    }

    for (const auto& frame : thermalFrames) {
        uint32_t count = static_cast<uint32_t>(frame.size());
        out.write(reinterpret_cast<const char*>(&count), sizeof(count));
        if (count > 0) {
            out.write(reinterpret_cast<const char*>(frame.data()),
                      count * sizeof(ThermalDeltaRecord));
        }
    }

    std::cout << "Saved bake: " << filepath << " ("
              << hydraulicSteps.size() << " hydraulic steps, "
              << thermalFrames.size() << " thermal frames)" << std::endl;
    return true;
}

// Replays a baked file at arbitrary playback speed
class ErosionPlayer {
private:
    DropletErosion terrainHelper;
    std::vector<HydraulicStepRecord> hydraulicSteps;
    std::vector<std::vector<ThermalDeltaRecord>> thermalFrames;
    size_t currentHydraulicIdx = 0;
    size_t currentThermalIdx = 0;

public:
    ErosionPlayer(const std::vector<glm::vec3>& initialVertices, int gridSize)
        : terrainHelper(initialVertices, gridSize) {}

    bool loadBake(const std::string& filepath) {
        std::ifstream in(filepath, std::ios::binary);
        if (!in) return false;

        ErosionBakeHeader header;
        in.read(reinterpret_cast<char*>(&header), sizeof(header));
        if (header.magic != 0x45524F44 || header.gridSize != static_cast<uint32_t>(terrainHelper.GRID_SIZE)) {
            std::cerr << "Bake header mismatch!" << std::endl;
            return false;
        }

        hydraulicSteps.resize(header.hydraulicStepCount);
        if (header.hydraulicStepCount > 0) {
            in.read(reinterpret_cast<char*>(hydraulicSteps.data()),
                    header.hydraulicStepCount * sizeof(HydraulicStepRecord));
        }

        thermalFrames.resize(header.thermalFrameCount);
        for (uint32_t f = 0; f < header.thermalFrameCount; ++f) {
            uint32_t count = 0;
            in.read(reinterpret_cast<char*>(&count), sizeof(count));
            thermalFrames[f].resize(count);
            if (count > 0) {
                in.read(reinterpret_cast<char*>(thermalFrames[f].data()),
                        count * sizeof(ThermalDeltaRecord));
            }
        }

        reset();
        return true;
    }

    void reset() {
        terrainHelper.heights = terrainHelper.heights_initial;
        currentHydraulicIdx = 0;
        currentThermalIdx = 0;
    }

    bool isFinished() const {
        return currentHydraulicIdx >= hydraulicSteps.size() &&
               currentThermalIdx >= thermalFrames.size();
    }

    // Advances the replay by `stepsToAdvance` hydraulic steps (or 1 thermal frame once hydraulic finishes)
    // Returns true if the mesh changed this frame
    bool advance(size_t stepsToAdvance) {
        if (isFinished() || stepsToAdvance == 0) return false;

        if (currentHydraulicIdx < hydraulicSteps.size()) {
            size_t target = std::min(hydraulicSteps.size(), currentHydraulicIdx + stepsToAdvance);
            while (currentHydraulicIdx < target) {
                const auto& rec = hydraulicSteps[currentHydraulicIdx++];
                if (rec.deltaSediment > 0.0f) {
                    terrainHelper.addSediment(rec.x, rec.z, rec.deltaSediment);
                } else {
                    terrainHelper.removeSediment(rec.x, rec.z, -rec.deltaSediment);
                }
            }
            return true;
        }

        if (currentThermalIdx < thermalFrames.size()) {
            for (const auto& d : thermalFrames[currentThermalIdx++]) {
                terrainHelper.heights[d.vertexIndex] += d.deltaY;
            }
            return true;
        }

        return false;
    }

    void applyToVertices(std::vector<glm::vec3>& vertices) const {
        terrainHelper.updateHeights(vertices);
    }

    // Current active droplet position (useful if you want to render droplet particles!)
    glm::vec3 currentDropletPos() const {
        if (hydraulicSteps.empty()) return glm::vec3(0.0f);
        size_t idx = std::min(currentHydraulicIdx, hydraulicSteps.size() - 1);
        return glm::vec3(hydraulicSteps[idx].x, 0.0f, hydraulicSteps[idx].z);
    }
};

#endif