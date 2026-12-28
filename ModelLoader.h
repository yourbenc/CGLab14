#pragma once

#include <string>
#include <vector>
#include <GL/glew.h>


struct LoadedModel
{
    std::vector<float> vertices;
    unsigned int vertexCount = 0;
};

LoadedModel LoadOBJ(const std::string& filepath);