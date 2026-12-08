#ifndef PERLIN_H
#define PERLIN_H
#include<vector>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
#include<random>
#include<algorithm>

class PerlinNoise2D{
    private:
    std::vector<glm::vec2> g = {{1,1},{-1,1},{1,-1},{-1,-1},{1,0},{-1,0},{0,1},{0,-1}};
    std::vector<int> perm;
    int hash(float i, float j){
        return perm[perm[((int)i)%256]+((int)j)%256]%8;
    }

    float fade(float t) {
        return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
    }

    float lerp(float a, float b, float w) {
        return a + w * (b - a);
    }

    public:
        PerlinNoise2D(){
            for(int i=0; i<256; i++) perm.push_back(i);
            std::random_device rd;
            std::mt19937 gen(rd());
            std::shuffle(perm.begin(), perm.end(), gen);
            for(int i=0; i<256;i++) perm.push_back(perm[i]);
        }

        float evaluate(float x, float z){
            float i = std::floorf(x), j = std::floorf(z);
            float u = x - i, v = z - j;
            glm::vec2 uv = glm::vec2(u,v);
            glm::vec2 g00 = g[hash(i,j)];
            glm::vec2 g10 = g[hash(i+1,j)];
            glm::vec2 g01 = g[hash(i,j+1)];
            glm::vec2 g11 = g[hash(i+1,j+1)];

            float s00 = glm::dot(g00, uv);
            float s10 = glm::dot(g10, uv - glm::vec2(1.0f, 0.0f));
            float s01 = glm::dot(g01, uv - glm::vec2(0.0f, 1.0f));
            float s11 = glm::dot(g11, uv - glm::vec2(1.0f, 1.0f));

            float uSmooth = fade(u);
            float vSmooth = fade(v);

            float nBottom = lerp(s00,s10,uSmooth);
            float nTop = lerp(s01,s11,uSmooth);

            float result = lerp(nBottom, nTop, vSmooth);

            return result;
        }
};

#endif