#pragma once

#include <string>
#include <vector>
#include <GL/glew.h>


struct LoadedModel
{
    // Формат вершины: позиция (3) + UV (2) + нормаль (3) = 8 float.
    std::vector<float> vertices;
    unsigned int vertexCount = 0;
};

LoadedModel LoadOBJ(const std::string& filepath);