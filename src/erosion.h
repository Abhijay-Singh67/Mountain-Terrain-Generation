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
    public:
        std::vector<float> heights;
        std::vector<float> heights_initial;
        int GRID_SIZE;
        float INERTIA;
        int DROP_AGE = 64;
        DropletErosion(std::vector<glm::vec3>& vertices, int GRID_SIZE, float inertia){
            for(int i=0; i<vertices.size(); i+=2){
                heights.push_back(vertices[i].y);
                this->GRID_SIZE = GRID_SIZE;
                this->INERTIA = inertia;
            }
            heights_initial = heights;
        }

        void simulate(){
            //Choose a random drop location
            glm::vec3 pos = glm::vec3(randomFloat(0,GRID_SIZE-1),0.0f,randomFloat(0,GRID_SIZE-1)); //x or z shouldnt be GRID_SIZE-1
            glm::vec3 dir = glm::vec3(0.0f);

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
                    float currHeight = sampleHeight(pos.x,pos.z);
                    std::cout<<"Position: ("<<pos.x<<","<<pos.z<<") , Gradient: ("<<grad.x<<","<<grad.z<<") , Height Change: "<<sampleHeight((pos+dir).x,(pos+dir).z)-currHeight<<std::endl;
                    pos = pos + dir;
                }else{
                    std::cout<<"The sampling position for the droplet is out of bounds!!"<<std::endl;
                    break;
                }
            }
            
            
        }

        void simulate(float x, float z){
            glm::vec3 pos = glm::vec3(x,0.0f,z);
            glm::vec3 dir = glm::vec3(0.0f);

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
                    float currHeight = sampleHeight(pos.x,pos.z);
                    std::cout<<"Position: ("<<pos.x<<","<<pos.z<<") , Gradient: ("<<grad.x<<","<<grad.z<<") , Height Change: "<<sampleHeight((pos+dir).x,(pos+dir).z)-currHeight<<std::endl;
                    pos = pos + dir;
                }else{
                    std::cout<<"The sampling position for the droplet is out of bounds!!"<<std::endl;
                    break;
                }
            }
        }
};

#endif