#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <iostream>
#include <fstream>
#include <thread>
#include <atomic>
#include <vector>
#include <array>
#include <string>
#include <random>
#include <nlohmann/json.hpp>
#include "font8x8_basic.h"
#include <glm/glm.hpp>
using json = nlohmann::json;

// const unsigned int WIDTH = 1920;
// const unsigned int HEIGHT = 1080;
constexpr double PI = 3.14159265358979323846;

const char* vertexShaderSource = R"(
#version 330 core
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aTexCoord;
out vec2 TexCoord;
void main() {
    gl_Position = vec4(aPos, 0.0, 1.0);
    TexCoord = aTexCoord;
}
)";

const char* fragmentShaderSource = R"(
#version 330 core
in vec2 TexCoord;
out vec4 FragColor;
uniform sampler2D screenTex;
void main() {
    FragColor = texture(screenTex, TexCoord);
}
)";

GLuint compileShader(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    return s;
}

GLuint createProgram() {
    GLuint v = compileShader(GL_VERTEX_SHADER, vertexShaderSource);
    GLuint f = compileShader(GL_FRAGMENT_SHADER, fragmentShaderSource);
    GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    glDeleteShader(v);
    glDeleteShader(f);
    return p;
}

struct Camera {
    glm::vec3 position;
    glm::vec3 forward;
    glm::vec3 right;
    glm::vec3 up;
    float fov;
};

struct Triangle {
    int v0, v1, v2;
    // int normalID;
    glm::vec3 normal;
    int materialID;
};

enum class MaterialType { Lambertian, Metal, Dielectric, Emissive };

struct Material {
    MaterialType type;
    glm::vec3 albedo;
    float roughness;
    float refractiveIndex;
    glm::vec3 emission;
};

struct Scene {
    std::vector<glm::vec3> vertices;
    std::vector<glm::vec3> normals;
    std::vector<Triangle> triangles;
    std::vector<Material> materials;
};

struct Ray {
    glm::vec3 origin;
    glm::vec3 direction; // Normalized
};

struct RenderState {
    int width;
    int height;
    Camera camera;
    Scene* scene;
    int iterations;
    float invWidth;
    float invHeight;
};

glm::vec3 normalizeRay(glm::vec3 direction) {
    return glm::normalize(direction);
}

uint32_t seed = 314159265;
inline uint8_t rand8() {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return (uint8_t)(seed & 0xFF);
}

std::optional<glm::vec3> ray_intersects_triangle(const RenderState state, const glm::vec3 &ray_origin, const glm::vec3 &ray_vector, const Triangle& triangle) {
    constexpr float epsilon = std::numeric_limits<float>::epsilon();

    glm::vec3 edge1 = state.scene->vertices[triangle.v1] - state.scene->vertices[triangle.v0];
    glm::vec3 edge2 = state.scene->vertices[triangle.v2] - state.scene->vertices[triangle.v0];

    // Backface culling, assuming CCW-wound triangles (vertices listed in counter-clockwise order when facing front of triangle)
    // I won't use this for now as my triangle vertices are listed randomly and I want to render both sides
    // const glm::vec3 normal = cross(edge1, edge2);
    // if (dot(normal, ray_vector) > 0) return {};

    glm::vec3 ray_cross_e2 = cross(ray_vector, edge2);
    float det = dot(edge1, ray_cross_e2);

    if (abs(det) < epsilon) return {}; // Ray is parallel to triangle

    float inv_det = 1.0 / det;
    glm::vec3 s = ray_origin - state.scene->vertices[triangle.v0];
    float u = inv_det * dot(s, ray_cross_e2);

    if (u < -epsilon || u - 1 > epsilon) return {}; // Ray passes outside edge2's bounds

    glm::vec3 s_cross_e1 = cross(s, edge1);
    float v = inv_det * dot(ray_vector, s_cross_e1);

    if (v < -epsilon || u + v - 1 > epsilon) return {}; // Ray passes outside edge1's bounds

    // The ray line intersects with the triangle
    // We compute t to find where on the ray the intersection is
    float t = inv_det * dot(edge2, s_cross_e1);

    if (t > epsilon) { // Ray intersection
        return glm::vec3(ray_origin + ray_vector * t); // Adding the vector multiplied by the distance onto the origin gives the intersection position
    } else { // This means that there is a line intersection but not a ray intersection
        return {};
    }
}

void calculatePixel(int x, int y, unsigned char& r, unsigned char& g, unsigned char& b, const RenderState& state) {
    // X is number of pixel across length of screen (0 - WIDTH)
    // Y is number of pixel down screen (0 - HEIGHT)
    // r, g, and b are references to the values for the pixel colour
    // Ray direction and position can be derived from camera values
    // r = rand8();
    // g = rand8();
    // b = rand8();
    // --- Empty triangles list protection ---
    if (state.scene->triangles.empty()) {
        r = 0;
        g = 0;
        b = 0;
        return;
    }

    // Random colours
    // r, g, b = rand8();

    // std::random_device rd;
    // std::mt19937 generator(rd());
    // std::uniform_real_distribution<float> distribution(0.0f, 1.0f);
    // float randomValueR = distribution(generator) * 255.0;
    // float randomValueG = distribution(generator) * 255.0;
    // float randomValueB = distribution(generator) * 255.0;
    // r = randomValueR;
    // g = randomValueG;
    // b = randomValueB;
    // return;

    // Start pixel as black
    r = 0;
    g = 0;
    b = 0;

    // Calculate ray
    Ray ray;
    ray.origin = state.camera.position;
    glm::vec3 rayCameraVector; // The rays direction relative to the camera
    float halfWidth = state.width / 2; // The number of degrees for a pixel changes depending on which pixel it is
    float halfHeight = state.height / 2;
    float halfFOV = state.camera.fov / 2;
    bool leftOfCamera;
    if (x < halfWidth) {
        leftOfCamera = true;
    } else {
        leftOfCamera = false;
    }
    // The halfFOV value is the angle, Opp is halfWidth, I need to find adjacent, then use that to find opp for the specific pixel
    // SOHCAHTOA
    // Opp and Adj -> TOA
    // tan(angle) = Opp/Adj
    // tan(halfFOV) = halfWidth/x
    // tan(halfFOV)(x) = halfWidth
    // x = halfWidth/tan(halfFOV)
    // However, tan() expects radians rather than degrees, so:
    // Degrees = Radians * 180/Pi
    // x = halfWidth/tan(halfFOV/(180/Pi))
    float Adj = halfWidth / tan(halfFOV/(180/PI));
    // std::cout << "halfWidth: ";
    // std::cout << halfWidth << std::endl;
    // std::cout << "halfFOV: ";
    // std::cout << halfFOV << std::endl;
    // std::cout << "Adj: ";
    // std::cout << Adj << std::endl;
    // Now, I can simply use Adj and calculate OppX using the pixel value
    float OppX;
    if (leftOfCamera) {
        OppX = (0 - halfWidth) + x;
    } else {
        OppX = x - halfWidth;
    }
    // std::cout << "OppX: ";
    // std::cout << OppX << std::endl;
    // std::cout << "Y: ";
    // std::cout << y << std::endl;
    // Now calculate OppY
    bool aboveCamera;
    if (y < halfHeight) {
        aboveCamera = true;
    } else {
        aboveCamera = false;
    }
    float OppY;
    if (aboveCamera) {
        OppY = y + halfHeight;
    } else {
        OppY = halfHeight - y;
    }
    rayCameraVector = normalizeRay(glm::vec3(OppX, OppY, Adj));
    glm::vec3 rayWorldVector; // The rays direction relative to the world
    rayWorldVector = 
        rayCameraVector.x * state.camera.right
      + rayCameraVector.y * state.camera.up
      + rayCameraVector.z * state.camera.forward;
    rayWorldVector = normalizeRay(rayWorldVector);
    ray.direction = rayWorldVector;

    // Check every triangle in the scene
    for (const Triangle& triangle : state.scene->triangles) {
        // --- Convert world space to screen space [?] ---
        float minX = std::min(
            state.scene->vertices[triangle.v0][0],
            std::min(
                state.scene->vertices[triangle.v1][0],
                state.scene->vertices[triangle.v2][0]
            )
        );
        float maxX = std::max(
            state.scene->vertices[triangle.v0][0],
            std::max(
                state.scene->vertices[triangle.v1][0],
                state.scene->vertices[triangle.v2][0]
            )
        );
        float minY = std::min(
            state.scene->vertices[triangle.v0][1],
            std::min(
                state.scene->vertices[triangle.v1][1],
                state.scene->vertices[triangle.v2][1]
            )
        );
        float maxY = std::max(
            state.scene->vertices[triangle.v0][1],
            std::max(
                state.scene->vertices[triangle.v1][1],
                state.scene->vertices[triangle.v2][1]
            )
        );

        float triangleWidth = maxX - minX;
        float triangleHeight = maxY - minY;

        // Avoid division by 0 for flat triangle
        if (triangleWidth <= 0.0f || triangleHeight <= 0.0f) {
            continue;
        }

        float scaleX = state.width / triangleWidth;
        float scaleY = state.height / triangleHeight;
        float scale = std::min(scaleX, scaleY);
        std::vector<glm::vec2> screenVertices;
        for (const glm::vec3& vertex : {
            state.scene->vertices[triangle.v0],
            state.scene->vertices[triangle.v1],
            state.scene->vertices[triangle.v2]
        }) {
            float screenX = (vertex.x - minX) * scale;
            float screenY = (vertex.y - minY) * scale;
            screenVertices.push_back(glm::vec2(screenX, screenY));
        }
        glm::vec2 A = screenVertices[0];
        glm::vec2 B = screenVertices[1];
        glm::vec2 C = screenVertices[2];

        glm::vec2 P(x, y);
        // Vectors from A
        glm::vec2 v0 = B - A;
        glm::vec2 v1 = C - A;
        glm::vec2 v2 = P - A;
        // Compute dot products
        float d00 = glm::dot(v0, v0);
        float d01 = glm::dot(v0, v1);
        float d11 = glm::dot(v1, v1);
        float d20 = glm::dot(v2, v0);
        float d21 = glm::dot(v2, v1);
        // Compute barycentric coordinates
        float denom = d00 * d11 - d01 * d01; // This checks if two lines are parallel and therefore the triangle is flat (invalid)
        if (std::abs(denom) < 1e-6f) { // If invalid, return black pixel
            // r = 0;
            // g = 0;
            // b = 0;
            // return;
            continue;
        }

        float u = (d11 * d20 - d01 * d21) / denom;
        float v = (d00 * d21 - d01 * d20) / denom;
        float w = 1.0f - u - v;

        bool inside = (u >= 0) && (v >= 0) && (w >= 0);

        if (inside) {
            // r = 255;
            // g = 255;
            // b = 255;
            r = state.scene->materials[triangle.materialID].albedo.r * 255;
            g = state.scene->materials[triangle.materialID].albedo.g * 255;
            b = state.scene->materials[triangle.materialID].albedo.b * 255;
            return;
        }
    }
}

void calculatePixel2(int x, int y, unsigned char& r, unsigned char& g, unsigned char& b, const RenderState& state) {
    // X is number of pixel across length of screen (0 - WIDTH)
    // Y is number of pixel down screen (0 - HEIGHT)
    // r, g, and b are references to the values for the pixel colour
    // --- Empty triangles list protection ---
    if (state.scene->triangles.empty()) {
        r = 0;
        g = 0;
        b = 0;
        return;
    }

    r = 0;
    g = 0;
    b = 0;

    // Calculate ray
    Ray ray;
    ray.origin = state.camera.position;
    glm::vec3 rayCameraVector; // The rays direction relative to the camera
    float halfWidth = state.width / 2; // The number of degrees for a pixel changes depending on which pixel it is
    float halfHeight = state.height / 2;
    float halfFOV = state.camera.fov / 2;
    bool leftOfCamera;
    if (x < halfWidth) {
        leftOfCamera = true;
    } else {
        leftOfCamera = false;
    }
    // The halfFOV value is the angle, Opp is halfWidth, I need to find adjacent, then use that to find opp for the specific pixel
    // SOHCAHTOA
    // Opp and Adj -> TOA
    // tan(angle) = Opp/Adj
    // tan(halfFOV) = halfWidth/x
    // tan(halfFOV)(x) = halfWidth
    // x = halfWidth/tan(halfFOV)
    // However, tan() expects radians rather than degrees, so:
    // Degrees = Radians * 180/Pi
    // x = halfWidth/tan(halfFOV/(180/Pi))
    float Adj = halfWidth / tan(halfFOV/(180/PI));
    // Now, I can simply use Adj and calculate OppX using the pixel value
    // float OppX;
    // if (leftOfCamera) {
    //     OppX = (0 - halfWidth) + x;
    // } else {
    //     OppX = x - halfWidth;
    // }
    float OppX = (x + 0.5f) - halfWidth;
    // Now calculate OppY
    bool aboveCamera;
    if (y < halfHeight) {
        aboveCamera = true;
    } else {
        aboveCamera = false;
    }

    // float OppY;
    // if (aboveCamera) {
    //     OppY = y + halfHeight;
    // } else {
    //     OppY = halfHeight - y;
    // }
    // float OppY = halfHeight - (y + 0.05f);
    float OppY = halfHeight - (y + 0.5f);
    // float OppY = (y + 0.5f) - halfHeight;
    rayCameraVector = normalizeRay(glm::vec3(OppX, OppY, Adj));
    glm::vec3 rayWorldVector; // The rays direction relative to the world
    rayWorldVector = 
        rayCameraVector.x * state.camera.right
      + rayCameraVector.y * state.camera.up
      + rayCameraVector.z * state.camera.forward;
    rayWorldVector = normalizeRay(rayWorldVector);
    ray.direction = rayWorldVector;

    // Set up "z-buffer"
    float closestT = std::numeric_limits<float>::infinity();

    std::optional<glm::vec3> closestHit;
    const Triangle* closestTriangle = nullptr;

    // Check every triangle in the scene
    for (const Triangle& triangle : state.scene->triangles) {
        auto hit = ray_intersects_triangle(state, ray.origin, rayWorldVector, triangle);

        if (hit) {
            float t = glm::dot(*hit - ray.origin, ray.direction);
            
            if (t < closestT && t > 0.0f) {
                closestT = t;
                closestHit = *hit;
                closestTriangle = &triangle;
            }
        }
    }

    if (closestHit) {
        // Implement normal shading
        // glm::vec3 triangleNormal = state.scene->normals[closestTriangle->normalID];
        glm::vec3 triangleNormal = closestTriangle->normal;
        // std::cout << "triangleNormal x: ";
        // std::cout << triangleNormal.x << std::endl;
        // std::cout << "triangleNormal y: ";
        // std::cout << triangleNormal.y << std::endl;
        // std::cout << "triangleNormal z: ";
        // std::cout << triangleNormal.z << std::endl;

        glm::vec3 forwardNormal = {0, 0, 1};
        glm::vec3 referenceVector = state.camera.position;
        // double dotProduct = glm::dot(triangleNormal, forwardNormal);
        double dotProduct = glm::dot(triangleNormal, referenceVector);
        // std::cout << "Dot product: ";
        // std::cout << dotProduct << std::endl;

        r = state.scene->materials[closestTriangle->materialID].albedo.r * 255 * dotProduct;
        g = state.scene->materials[closestTriangle->materialID].albedo.g * 255 * dotProduct;
        b = state.scene->materials[closestTriangle->materialID].albedo.b * 255 * dotProduct;
    }
}

void renderChunk(
    int startY, int endY,
    std::vector<float>& accumPixels,
    std::vector<unsigned char>& pixels,
    const RenderState& state
) {
    const int width = state.width;
    float inv = 1.0f / (state.iterations + 1);

    for (int y = startY; y < endY; y++) {
        for (int x = 0; x < width; x++) {
            // int i = (y * width + x) * 3;
            int flippedY = state.height - 1 - y;
            int i = (flippedY * width + x) * 3;
            unsigned char r, g, b;

            calculatePixel2(x, y, r, g, b, state);

            accumPixels[i + 0] += (float)r;
            accumPixels[i + 1] += (float)g;
            accumPixels[i + 2] += (float)b;

            for (int c = 0; c < 3; c++) {
                float val = accumPixels[i + c] * inv;
                val = std::min(std::max(val, 0.0f), 255.0f);
                // pixels[i + c] = static_cast<unsigned char>(val);
                pixels.at(i + c) = static_cast<unsigned char>(val);
            }  

        }
    }
}

void resetImageAccumulation(
    std::vector<float>& accumPixels,
    std::vector<unsigned char>& pixels,
    RenderState& state
) {
    std::fill(accumPixels.begin(), accumPixels.end(), 0.0f);
    std::fill(pixels.begin(), pixels.end(), 0);
    state.iterations = 0;
}

int main() {
    // --- Read Configuration File ---
    std::ifstream file("config.json");
    if (!file.is_open()) {
        std::cerr << "Failed to open config.json" << std::endl;
        return 1;
    }
    json config;
    file >> config;
    // TODO: Implement better config error handling
    RenderState state;
    state.width = config["WIDTH"];
    state.height = config["HEIGHT"];
    state.iterations = 0;
    state.invWidth = 1.0f / state.width;
    state.invHeight = 1.0f / state.height;
    // if (!config.contains("WIDTH")) {
    //     std::cout << "Width parameter missing from config file. Defaulting to 1920." << std::endl;
    //     state.width = 1920;
    // } else if (!config["WIDTH"].is_number_integer() || config["WIDTH"].get<std::string>().empty()) {
    //     std::cout << "WIDTH.type(): " << config["WIDTH"].type() << std::endl;
    // } else {
    //     state.width = config["WIDTH"];
    // }

    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(state.width, state.height, "CPU Path Tracer", nullptr, nullptr);
    glfwMakeContextCurrent(window);
    gladLoadGLLoader((GLADloadproc)glfwGetProcAddress);

    std::vector<unsigned char> pixels(state.width * state.height * 3, 0);

    // --- Create texture ---
    GLuint tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, state.width, state.height, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);

    // --- Set up quad ---
    float verts[] = {-1, -1, 0, 0, 1, -1, 1, 0, 1, 1, 1, 1, -1, 1, 0, 1};
    unsigned int idx[] = {0,1,2, 2,3,0};
    GLuint VAO,VBO,EBO;
    glGenVertexArrays(1,&VAO);
    glGenBuffers(1,&VBO);
    glGenBuffers(1,&EBO);
    glBindVertexArray(VAO);
    glBindBuffer(GL_ARRAY_BUFFER,VBO);
    glBufferData(GL_ARRAY_BUFFER,sizeof(verts),verts,GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,EBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,sizeof(idx),idx,GL_STATIC_DRAW);
    glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,4*sizeof(float),(void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1,2,GL_FLOAT,GL_FALSE,4*sizeof(float),(void*)(2*sizeof(float)));
    glEnableVertexAttribArray(1);

    GLuint program = createProgram();
    glUseProgram(program);
    glUniform1i(glGetUniformLocation(program, "screenTex"), 0);

    // --- Create double PBOs ---
    GLuint pboIds[2];
    glGenBuffers(2, pboIds);
    for (int i=0;i<2;i++) {
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER, pboIds[i]);
        glBufferData(GL_PIXEL_UNPACK_BUFFER, state.width*state.height*3, nullptr, GL_STREAM_DRAW);
    }
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);

    int index = 0;      // current PBO
    int nextIndex = 1;  // previous PBO

    double lastTime = glfwGetTime();
    int frames = 0;
    float fps = 0.0f;
    
    std::vector<float> accumPixels(state.width * state.height * 3, 0.0f);

    // --- Create The Scene And Add Shapes ---
    Scene scene;
    state.scene = &scene;

    // scene.materials.push_back({
    //     MaterialType::Lambertian, // MaterialType type
    //     {1.0f, 0.2f, 0.2f},       // glm::vec3 albedo
    //     0.0f,                     // float roughness
    //     1.0f,                     // float refractiveIndex
    //     {0, 0, 0}                 // glm::vec3 emission
    // });
    // scene.materials.push_back({
    //     MaterialType::Lambertian, // MaterialType type
    //     {0.0f, 0.0f, 1.0f},       // glm::vec3 albedo
    //     0.0f,                     // float roughness
    //     1.0f,                     // float refractiveIndex
    //     {0, 0, 0}                 // glm::vec3 emission
    // });
    for (const auto& m : config["SCENE"]["MATERIALS"]) {
        MaterialType type;
        std::string typeString = m["TYPE"].get<std::string>();
        if(typeString == "Lambertian")
            type = MaterialType::Lambertian;
        else if (typeString == "Metal")
            type = MaterialType::Metal;
        else if (typeString == "Dielectric")
            type = MaterialType::Dielectric;
        else if (typeString == "Emissive")
            type = MaterialType::Emissive;
        else
            throw std::runtime_error("Unknown material type: " + typeString);
        
        glm::vec3 albedo(
            m["ALBEDO"][0].get<float>(),
            m["ALBEDO"][1].get<float>(),
            m["ALBEDO"][2].get<float>()
        );

        float roughness = m["ROUGHNESS"].get<float>();
        float refractiveIndex = m["REFRACTIVE_INDEX"].get<float>();

        glm::vec3 emission(
            m["EMISSION"][0].get<float>(),
            m["EMISSION"][1].get<float>(),
            m["EMISSION"][2].get<float>()
        );

        scene.materials.push_back({
            type,
            albedo,
            roughness,
            refractiveIndex,
            emission
        });
    }

    // glm::vec3 vertex1 = {0,0,0};
    // scene.vertices.push_back(vertex1);
    // glm::vec3 vertex2 = {1,0,0};
    // scene.vertices.push_back(vertex2);
    // glm::vec3 vertex3 = {1,1,1};
    // scene.vertices.push_back(vertex3);
    // glm::vec3 vertex4 = {0,1,1};
    // scene.vertices.push_back(vertex4);

    for (const auto& v : config["SCENE"]["VERTICES"]) {
        glm::vec3 vertex(
            v[0].get<float>(), 
            v[1].get<float>(), 
            v[2].get<float>());
        scene.vertices.push_back(vertex);
    }

    // glm::vec3 normal = {0,0,1};

    for (const auto& n : config["SCENE"]["NORMALS"]) {
        glm::vec3 normal(
            n[0].get<float>(),
            n[1].get<float>(),
            n[2].get<float>()
        );
        scene.normals.push_back(normal);
    }

    // Triangle triangle1 = {0,1,2, normal, 0};
    // scene.triangles.push_back(triangle1);
    // Triangle triangle2 = {0,1,3, normal, 1};
    // scene.triangles.push_back(triangle2);

    for (const auto& t : config["SCENE"]["TRIANGLES"]) { // For each triangle in the config file (each triangle will be referenced inside the loop as t)
        std::cout << "Creating triangle" << std::endl;
        Triangle triangle{ // Create a triangle object
            // Asign values from t (config triangle) to new triangle object
            t["VERTICES"][0].get<int>(),
            t["VERTICES"][1].get<int>(),
            t["VERTICES"][2].get<int>(),
            // t["NORMAL"].get<int>(),
            glm::vec3 {1,0,0},
            t["MATERIAL"].get<int>()
        };
        // Calculate the normal vector
        std::cout << "Calculating normal vector" << std::endl;
        glm::vec3 edge1 = scene.vertices[triangle.v1] - scene.vertices[triangle.v0];
        glm::vec3 edge2 = scene.vertices[triangle.v2] - scene.vertices[triangle.v0];
        glm::vec3 normal = glm::normalize(glm::cross(edge1, edge2));
        triangle.normal = normal;
        std::cout << "Normal vector: ";
        std::cout << triangle.normal.x;
        std::cout << ",";
        std::cout << triangle.normal.y;
        std::cout << ",";
        std::cout << triangle.normal.z << std::endl;

        scene.triangles.push_back(triangle); // Add new triangle object to scene
        std::cout << "Pushed to list" << std::endl;

        std::cout << "Triangle: " << std::endl;
        std::cout << "triangle.normal.x: ";
        std::cout << triangle.normal.x << std::endl;
        std::cout << "triangle.normal.y: ";
        std::cout << triangle.normal.y << std::endl;
        std::cout << "triangle.normal.z: ";
        std::cout << triangle.normal.z << std::endl;
    }

    // --- Create camera ---
    Camera camera{
        glm::vec3{0,0,-10}, // Position
        glm::vec3{0,0,1}, // Forward
        glm::vec3{1,0,0}, // Right
        glm::vec3{0,1,0}, // Up
        90.0 // FOV
    };
    state.camera = camera;

    // --- Debug ---
    std::cout << "Hello" << std::endl;
    if (!scene.vertices.empty()) {
        // glm::vec3 v = scene.vertices[0];
        // std::cout << v.x << ", " << v.y << ", " << v.z << std::endl;
        for (const auto& v : scene.vertices) {
            std::cout << v.x << ", " << v.y << ", " << v.z << std::endl;
        }
    } else {
        std::cout << "The vertices vector is empty" << std::endl;
    }

    std::cout << "Starting application loop" << std::endl;
    while (!glfwWindowShouldClose(window)) {
        // std::cout << "Calculating FPS" << std::endl;
        double now = glfwGetTime();
        frames++;
        if (now - lastTime >= 1.0) {
            fps = frames / (now - lastTime);
            frames = 0;
            lastTime = now;
        }

        // Rotating the camera

        if (glfwGetKey(window, GLFW_KEY_J) == GLFW_PRESS) {
            std::cout << "Pressed J" << std::endl;
            state.camera.forward = normalizeRay(glm::vec3{-1.0, 0.0, 2.0});
            state.camera.right = normalizeRay(glm::vec3{2.0, 0.0, 1.0});
            resetImageAccumulation(accumPixels, pixels, state);
        }

        if (glfwGetKey(window, GLFW_KEY_L) == GLFW_PRESS) {
            std::cout << "Pressed L" << std::endl;
            state.camera.forward = normalizeRay(glm::vec3{1.0, 0.0, 2.0});
            state.camera.right = normalizeRay(glm::vec3{2.0, 0.0, -1.0});
            resetImageAccumulation(accumPixels, pixels, state);
        }

        // Moving the camera relative to direction
        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) {
            // Move the camera forwards
            std::cout << "Pressed W" << std::endl;
            state.camera.position = state.camera.position + (state.camera.forward * glm::vec3{0.2,0.2,0.2});
            resetImageAccumulation(accumPixels, pixels, state);
        }
        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) {
            // Move the camera backwards
            std::cout << "Pressed W" << std::endl;
            state.camera.position = state.camera.position - (state.camera.forward * glm::vec3{0.2,0.2,0.2});
            resetImageAccumulation(accumPixels, pixels, state);
        }
        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) {
            // Move the camera to the left
            std::cout << "Pressed A" << std::endl;
            state.camera.position = state.camera.position - (state.camera.right * glm::vec3{0.2,0.2,0.2});
            resetImageAccumulation(accumPixels, pixels, state);
        }
        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) {
            // Move camera to the right
            std::cout << "Pressed D" << std::endl;
            state.camera.position = state.camera.position + (state.camera.right * glm::vec3{0.2,0.2,0.2});
            resetImageAccumulation(accumPixels, pixels, state);
        }
        // if (glfwGetKey(window, GLFW_KEY_Q) == GLFW_PRESS) {
        //     // Move camera down
        //     std::cout << "Pressed Q" << std::endl;
        //     state.camera.position = state.camera.position - (state.camera.up * glm::vec3{0.2,0.2,0.2});
        //     resetImageAccumulation(accumPixels, pixels, state);
        // }
        // if (glfwGetKey(window, GLFW_KEY_E) == GLFW_PRESS) {
        //     // Move camera up
        //     std::cout << "Pressed E" << std::endl;
        //     state.camera.position = state.camera.position + (state.camera.up * glm::vec3{0.2,0.2,0.2});
        //     resetImageAccumulation(accumPixels, pixels, state);
        // }

        // Moving the camera
        if (glfwGetKey(window, GLFW_KEY_Q) == GLFW_PRESS) {
            std::cout << "Pressed Q" << std::endl;
            state.camera.position[1] = state.camera.position[1] - 0.1;
            resetImageAccumulation(accumPixels, pixels, state);
        }
        if (glfwGetKey(window, GLFW_KEY_E) == GLFW_PRESS) {
            std::cout << "Pressed E" << std::endl;
            state.camera.position[1] = state.camera.position[1] + 0.1;
            resetImageAccumulation(accumPixels, pixels, state);
        }
        // if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) {
        //     std::cout << "Pressed A" << std::endl;
        //     state.camera.position[0] = state.camera.position[0] - 0.1;
        //     resetImageAccumulation(accumPixels, pixels, state);
        // }
        // if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) {
        //     std::cout << "Pressed D" << std::endl;
        //     state.camera.position[0] = state.camera.position[0] + 0.1;
        //     resetImageAccumulation(accumPixels, pixels, state);
        // }
        // if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) {
        //     std::cout << "Pressed W" << std::endl;
        //     state.camera.position[2] = state.camera.position[2] + 0.1;
        //     resetImageAccumulation(accumPixels, pixels, state);
        // }
        // if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) {
        //     std::cout << "Pressed S" << std::endl;
        //     state.camera.position[2] = state.camera.position[2] - 0.1;
        //     resetImageAccumulation(accumPixels, pixels, state);
        // }

        unsigned char r, g, b;

        if (glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS) {
            state.camera.fov = config["FOV"]*1.1;
            resetImageAccumulation(accumPixels, pixels, state);
        } else {
            state.camera.fov = config["FOV"];
            resetImageAccumulation(accumPixels, pixels, state);
        }

        // --- Fill pixel buffer with multithreading ---
        // std::cout << "Handling multithreading" << std::endl;
        int numThreads = std::thread::hardware_concurrency();
        if (numThreads == 0) numThreads = 4;  // fallback

        std::vector<std::thread> threads;
        threads.reserve(numThreads);

        int rowsPerThread = state.height / numThreads;

        for (int t = 0; t < numThreads; t++) {
            // std::cout << "Creating thread" << std::endl;
            int startY = t * rowsPerThread;
            int endY = (t == numThreads - 1) ? state.height : startY + rowsPerThread;

            // threads.emplace_back(
            //     renderChunk,
            //     startY,
            //     endY,
            //     std::ref(accumPixels),
            //     std::ref(pixels),
            //     std::cref(state)
            // );
            threads.emplace_back(
                [startY, endY, &accumPixels, &pixels, &state]() {
                    try {
                        // std::cout << "Thread started: " << startY << " -> " << endY << std::endl;

                        renderChunk(
                            startY,
                            endY,
                            accumPixels,
                            pixels,
                            state
                        );
                        // std::cout << "Thread finished" << std::endl;
                    }
                    catch (const std::exception& e) {
                        // std::cout << "Thread exception: " << e.what() << std::endl;
                    }
                    catch (...) {
                        // std::cout << "Unknown thread exception" << std::endl;
                    }
                }
            );
        }
        // Wait for all threads
        // std::cout << "Waiting for threads" << std::endl;
        for (auto& th : threads) {
            if (th.joinable()) {
                th.join();
            }
        }
        state.iterations++;

        // --- Draw FPS ---
        // std::cout << "Drawing FPS" << std::endl;
        std::string fpsText = "FPS: " + std::to_string((int)fps) + "\nHello";
        drawText(10,10,fpsText,pixels,state.width,state.height);

        // --- Upload pixels using PBO ---
        // std::cout << "Upload pixels using PBO" << std::endl;
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER, pboIds[index]);
        glBufferData(GL_PIXEL_UNPACK_BUFFER, state.width*state.height*3, nullptr, GL_STREAM_DRAW); // orphan previous data
        void* ptr = glMapBuffer(GL_PIXEL_UNPACK_BUFFER, GL_WRITE_ONLY);
        if(ptr) {
            memcpy(ptr, pixels.data(), state.width*state.height*3);
            glUnmapBuffer(GL_PIXEL_UNPACK_BUFFER);
        }

        glBindTexture(GL_TEXTURE_2D, tex);
        glTexSubImage2D(GL_TEXTURE_2D,0,0,0,state.width,state.height,GL_RGB,GL_UNSIGNED_BYTE,nullptr);

        // Swap PBOs
        std::swap(index,nextIndex);
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);

        // --- Draw quad ---
        glClear(GL_COLOR_BUFFER_BIT);
        glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_INT,0);
        glfwSwapInterval(0);
        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    glDeleteBuffers(2,pboIds);
    glfwTerminate();
}
