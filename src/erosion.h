#ifndef EROSION_H
#define EROSION_H

#include<vector>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <random>
#include<iostream>

class DropletErosion{
    private:

        bool validSamplingPosition(float x, float z){
            if(x<0 || x>=GRID_SIZE-1) return false;
            if(z<0 || z>=GRID_SIZE-1) return false;
            return true;
        }

        float randomFloat(float min, float max) {
            static std::mt19937 gen(std::random_device{}());
            std::uniform_real_distribution<float> dist(min, max);
            return dist(gen);
        }

        float sampleHeight(float x, float z){
            float fx = std::floorf(x), fz = std::floorf(z);
            int i = (int)fx, j = (int)fz;
            float u = x - i;
            float v = z - j;
            float height = (1-u)*(1-v)*heights[GRID_SIZE*i+j] + u*(1-v)*heights[GRID_SIZE*(i+1)+j]+(1-u)*v*heights[GRID_SIZE*i+(j+1)] + u*v*heights[GRID_SIZE*(i+1)+(j+1)];
            return height;
        }

        glm::vec3 sampleGradient(float x, float z){ //{dh/dx,dh/dz}
            float fx = std::floorf(x), fz = std::floorf(z);
            int i = (int)fx, j = (int)fz;
            float u = x - i;
            float v = z - j;
            float dh_dx = (1-v)*(heights[GRID_SIZE*(i+1)+j] - heights[GRID_SIZE*i+j]) + v*(heights[GRID_SIZE*(i+1)+(j+1)] - heights[GRID_SIZE*i+(j+1)]);
            float dh_dz = (1-u)*(heights[GRID_SIZE*i+(j+1)] - heights[GRID_SIZE*i+j]) + u*(heights[GRID_SIZE*(i+1)+(j+1)] - heights[GRID_SIZE*(i+1)+j]);
            return glm::vec3(dh_dx,0.0f,dh_dz);
        }

        void addSediment(float x, float z, float q){
            float fx = std::floorf(x), fz = std::floorf(z);
            int i = (int)fx, j = (int)fz;
            float u = x - i;
            float v = z - j;
            heights[GRID_SIZE*i+j] += (1-u)*(1-v)*q;
            heights[GRID_SIZE*(i+1)+j] += u*(1-v)*q;
            heights[GRID_SIZE*i+(j+1)] += (1-u)*v*q;
            heights[GRID_SIZE*(i+1)+(j+1)] += u*v*q;
        }

        float removeSediment(float x, float z, float q){
            //First we find the points to remove sediments from
            float fx = std::floorf(x), fz = std::floorf(z);
            int i = (int)fx, j = (int)fz;
            float bound_x_min = std::max(0.0f,i-BRUSH_RADIUS), bound_x_max = std::min((float)GRID_SIZE-1, i+1+BRUSH_RADIUS);
            float bound_z_min = std::max(0.0f,j-BRUSH_RADIUS), bound_z_max = std::min((float)GRID_SIZE-1, j+1+BRUSH_RADIUS);
            //Next we assign weights to all the valid points
            std::vector<std::pair<glm::vec3,float>> weights;
            float WEIGHT_SUM = 0.0f;
            for(float t = bound_x_min; t<=bound_x_max; t++){
                for(float k = bound_z_min; k<=bound_z_max; k++){
                    float d = std::sqrtf(std::pow(t-x,2)+std::pow(k-z,2));
                    if(d<=3.0f){
                        float weight = std::max(0.0f,BRUSH_RADIUS - d);
                        weights.push_back({glm::vec3(t,0.0f,k),weight});
                        WEIGHT_SUM += weight;
                    }
                }
            }
            //Now we remove sediments from those points
            float TOTAL_REMOVED = 0.0f;
            for(auto& [v,w]:weights){
                float ft = std::floorf(v.x), fk = std::floorf(v.z);
                int t = (int)ft, k = (int)fk;
                float available = std::max(0.0f, heights[GRID_SIZE * t + k]);
                float removed = std::min(available, q*w/WEIGHT_SUM);
                TOTAL_REMOVED += removed;
                heights[GRID_SIZE*t + k] -= removed;
            }

            return TOTAL_REMOVED;
        }
    public:
        std::vector<float> heights;
        std::vector<float> heights_initial;
        int GRID_SIZE;
        float INERTIA;
        int DROP_AGE = 64;
        float SPEED = 1.0f;
        float WATER = 1.0f;
        float SEDIMENT = 0.0f;
        float Kc = 4.0f;
        float minSlope = 0.01f;
        float Kd = 0.2f;
        float Ke = 0.2f;
        float BRUSH_RADIUS = 3.0f;
        float g = 1.0f;
        float EVAPORATION_PER_STEP = 0.02f;
        float SPEED_EPSILON = 1e-4f;
        float WATER_MIN = 0.01f;
        DropletErosion(std::vector<glm::vec3>& vertices, int GRID_SIZE, float inertia){
            for(int i=0; i<vertices.size(); i+=2){
                heights.push_back(vertices[i].y);
                this->GRID_SIZE = GRID_SIZE;
                this->INERTIA = inertia;
            }
            heights_initial = heights;
        }

        void simulate(){
            //Make a droplet at a random location
            //Choose a random drop location
            glm::vec3 pos = glm::vec3(randomFloat(0,GRID_SIZE-1),0.0f,randomFloat(0,GRID_SIZE-1)); //x or z shouldnt be GRID_SIZE-1
            glm::vec3 dir = glm::vec3(0.0f);
            float speed = SPEED;
            float water = WATER;
            float sediment = SEDIMENT;

            //Make it flow
            for(int i=0; i<DROP_AGE; i++){
                if(validSamplingPosition(pos.x,pos.z)){
                    //Sample the gradient at p
                    glm::vec3 grad = sampleGradient(pos.x,pos.z);
                    glm::vec3 c = INERTIA*dir - (1-INERTIA)*grad;
                    if(glm::length(c)<1e-5){
                        std::cout<<"Gradient has become too small so stopping the droplet!!"<<std::endl;
                        break;
                    }
                    dir = c/glm::length(c);
                    glm::vec3 nextPos = pos + dir;
                    if(!validSamplingPosition(nextPos.x,nextPos.z)){
                        std::cout<<"The next sampling position for the droplet is out of bounds!!"<<std::endl;
                        break;
                    }

                    //Adding or Removing Sediment
                    float deltaH = sampleHeight(nextPos.x,nextPos.z) - sampleHeight(pos.x,pos.z);
                    float cap = Kc*std::max(-deltaH, 0.01f)*speed*water;
                    if(deltaH>0){
                        float q = std::min(sediment,deltaH);
                        addSediment(pos.x,pos.z,q);
                        sediment -= q;
                    }else{
                        if(sediment>cap){
                            float q = Kd*(sediment - cap);
                            addSediment(pos.x,pos.z,q);
                            sediment -= q;
                        }else{
                            float q = std::min(Ke*(cap-sediment),-deltaH);
                            float removed = removeSediment(pos.x,pos.z,q);
                            sediment += removed;
                        }
                    }

                    //Energy Updation
                    speed = std::sqrt(std::max(0.0f,speed*speed - 2*g*deltaH));
                    water *= (1-EVAPORATION_PER_STEP);
                    if(speed<SPEED_EPSILON || water < WATER_MIN){
                        std::cout<<"The drop has either stalled or evaporated!!"<<std::endl;
                        break;
                    }
                    //Update Position
                    pos = nextPos;
                    
                }else{
                    std::cout<<"The sampling position for the droplet is out of bounds!!"<<std::endl;
                    break;
                }
            }
            
            if(validSamplingPosition(pos.x,pos.z) && sediment>0){
                addSediment(pos.x,pos.z,sediment);
            }
            
        }

        void simulateDroplets(int N){
            for(int i=0; i<N; i++){
                simulate();
            }
        }

        void updateHeights(std::vector<glm::vec3>& vertices){
            for(int i=0; i<vertices.size(); i+=2){
                vertices[i].y = heights[i/2];
            }
        }

        void resetHeights(std::vector<glm::vec3>& vertices){
            for(int i=0; i<vertices.size(); i+=2){
                vertices[i].y = heights_initial[i/2];
            }
            heights = heights_initial;
        }
};

#endif