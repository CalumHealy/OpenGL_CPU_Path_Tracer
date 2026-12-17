# CPU OpenGL Path Tracer Dev Log

## 3/12/2025 22:47
ChatGPT has done pretty much everything up to this point. I came up with some of the logic and was familiar with some of the techniques, but ChatGPT did most of the implementation. I left it off last night after implementing the noise generation and averaging, and must now implement a more efficient randomo generator, and clean up the code.  
With the old random_device/distrib random generation, 1920x1080 is getting about 40FPS. 

## 3/12/2025 22:57
The new random generator is a pseudo-random number generator (PRNG) based on an xorshift algorithm. The seed is a "random" number. The lines with "seed ^= seed << x;" then change the seed by shifting left/right (indicated by direction of arrows) by x bits, then XORs with itself. The function then takes the lowest 8 bits of the updated seed, casts it to uint8_t, and therefore returns a random number between 0 and 255.  
With this new bitwise PRNG, a resolution of 1920x1080 is getting about 85FPS. 

## 16/12/2025 15:32
Last night I added the scene structure with triangles, vertices, materials, camera, etc. I modified calculatePixel() to scale a single triangle so that its world space coordinates matched the screen space coordinates such that it was as large as possible while filling the screen, with (0,0) at the bottom left of the screen.  
I also started implementing a config file system using nlohmann's JSON library, all in a single header file. I must finish this integration now and decide on a format for the config file. I'll probably have a list of vertices, a lift of triangles, list of materials, etc. Much easier to define then there than in code. OBJ file parsing would be better, but I might leave that for the next version of this project (shader support), but I might add it into this one.  
An issue that arose last night is I can no longer launch the program from Visual Studio, I must do the usual configuring and generating in CMake, build it in Visual Studio, but then launch it from the command line by going to "C:\Users\calum\Random Documents\Code Projects\OpenGL\OpenGL_CPU_Path_Tracer", and then run "build\Release\OpenGLProject.exe". Not an ideal situation, but I'll try again to fix it at some point in the future, maybe. 

## 18/12/2025 1:27
I'm currently experimenting with accessing config file variables. I have the following config file: 
```
{
    "WIDTH": 1920,
    "HEIGHT": 1080,
    "FOV": 90,
    "VERTICES": [
        [0.0, 0.0, 0.0],
        [1.0, 0.0, 0.0],
        [1.0, 1.0, 1.0],
        [2.0, 2.0, 2.0],
        [3.0, 3.0, 3.0]
    ],
    "TRIANGLES": [
        [0, 1, 2, [0.0, 0.0, 1.0], 0]
    ],
    "CAMERA": {
        "POSITION": [0.0, 0.0, -10.0],
        "FORWARD": [0.0, 0.0, 1.0],
        "RIGHT": [],
        "UP": []
    }
}
```
and the following code
```
    int width = config["WIDTH"];
    int height = config["HEIGHT"];
    float fov = config["FOV"];
    std::cout << width << std::endl;
    // TODO: Modify code to use config file
    float cameraPositionZ = config["CAMERA"]["POSITION"][2];
    std::cout << "Camera Position Z: " << cameraPositionZ << std::endl;
    int verticesListLength = config["VERTICES"].size();
    std::cout << "Vertices List Length: " << verticesListLength << std::endl;
```
and with these I got the following output: 
```
1920
Camera Position Z: -10
Vertices List Length: 5
```
Excellent! 

## 18/12/2025 2:21
Running the code using config["THING"] every time resulted in 1FPS (or likely lower, but the counter showed 1). This is because accessing the JSON object is very slow, and I was doing it for every pixel. I was also copying the data which is bad. I am now working on a RenderState struct which will be much better. ChatGPT described the optimal mental model in phases: 
- Phase 1 - Configuration:
    - Read JSON
    - Validate
    - Build Scene, Camera, Materials
- Phase 2 - Freeze State:
    - Build RenderState
    - Everything becomes read-only
- Phase 3 - Rendering:
    - Threads read from RenderState
    - No mutation except output buffers

## 18/12/2025 3:08
I replaced the config["THING"] with the RenderState and the FPS is now up to ~21FPS. The current state of the code is in commit 99a70f2513802460de1bd50ced8bc569e22bb9d8 (Forgot to add main.cpp changes to previous commit, adding now (I need to learn how to change/undo git commits)). I just noticed that the triangle starts to fade after a while, and goes completely black, then reappears at full brightness, only to fade again repeatedly. Something is going on with the iterations/scene data. 

## 18/12/2025 3:15
I just replaced 
```
threads.emplace_back(
                renderChunk,
                startY,
                endY,
                std::ref(accumPixels),
                std::ref(pixels),
                state
            );
```
with 
```
threads.emplace_back(
                renderChunk,
                startY,
                endY,
                std::ref(accumPixels),
                std::ref(pixels),
                std::cref(state)
            );
```
and the fading is now much slower. This indicates that the state object is the cause of the issue. I will ask Chet Jeopardy. One thing to note thought is that the FPS was the same. 

## 18/12/2025 4:19
I asked ChatGPT. I pointed out that I was incrementing the old iterations variable and not state.iterations, but I was using state.iterations in the averaging. I fixed this but the issue was still there. ChatGPT also said that clamping is essential in the pixel assigning lines. The last of these four methods uses clamping. 
```
            // pixels[i + 0] = accumPixels[i + 0] / (state.iterations + 1);
            // pixels[i + 1] = accumPixels[i + 1] / (state.iterations + 1);
            // pixels[i + 2] = accumPixels[i + 2] / (state.iterations + 1);

            // pixels[i + 0] = (unsigned char)(accumPixels[i + 0] / (state.iterations + 1));
            // pixels[i + 1] = (unsigned char)(accumPixels[i + 1] / (state.iterations + 1));
            // pixels[i + 2] = (unsigned char)(accumPixels[i + 2] / (state.iterations + 1));

            // pixels[i + 0] = static_cast<unsigned char>((accumPixels[i + 0] / (state.iterations + 1)));
            // pixels[i + 1] = static_cast<unsigned char>((accumPixels[i + 1] / (state.iterations + 1)));
            // pixels[i + 2] = static_cast<unsigned char>((accumPixels[i + 2] / (state.iterations + 1)));
            
            float inv = 1.0f / state.iterations;
            pixels[i + 0] = (unsigned char)glm::clamp(accumPixels[i + 0] * inv, 0.0f, 255.0f);
            pixels[i + 1] = (unsigned char)glm::clamp(accumPixels[i + 1] * inv, 0.0f, 255.0f);
            pixels[i + 2] = (unsigned char)glm::clamp(accumPixels[i + 2] * inv, 0.0f, 255.0f);
```
ChatGPT says that the first method is fine if the values are definitely between 0 and 255, but when I implement emissive materials or multiple samples, I can get values below 0 or above 255. The clamping solves this, so I will keep the clamping. 

## 18/12/2025 4:33
Chet gave me a very different form of this which removes the glm::clamp and just uses conditional checks to keep it between 0 and 255. It now also puts the assigning in a loop, which probably helps reduce duplication with new multiple lines of conditionals. 
```
    for (int y = startY; y < endY; y++) {
        for (int x = 0; x < width; x++) {

            int i = (y * width + x) * 3;

            calculatePixel(x, y, r, g, b, state);

            accumPixels[i + 0] += (float)r;
            accumPixels[i + 1] += (float)g;
            accumPixels[i + 2] += (float)b;

            float inv = 1.0f / (state.iterations + 1);

            for (int c = 0; c < 3; c++) {
                float val = accumPixels[i + c] * inv;
                if (val < 0.0f) val = 0.0f;
                else if (val > 255.0f) val = 255.0f;
                pixels[i + c] = static_cast<unsigned char>(val);
            }  

        }
    }
```
FPS is now around 33. 


## 18/12/2025 4:44
If else has now been replaced with std::min/max. The two of these apparently compile to similarly fast instructions so neither is objectively better than the other, but min/max shows intention better than if/else and it removes a line of code, so I'll go with it. It'ls also kind of cooler. 
```
val = std::min(std::max(val, 0.0f), 255.0f);
```
I'm not sure how I ended up doing all this when I'm supposed to be working on config file implementation. I think it was state.scene causing issues with pointers, and then I fell down an optimization rabbit hole. I think it might be time to clean up some code a little, remove unnecessary comments. 

## 18/12/2025 5:07
I did a little work on the structure of the config file and now closer resembles the structure of the code with the scene object and stuff, and it is more readable now with named variables inside Triangle and stuff instead of a single list containing multiple numbers for different things. 

## 19/12/2025 8:25
I have added the GLM folder to the repository. I must now continue working on the config file support. 

## 16/4/2026 13:28
I am trying to get back into this project, so I must figure out a few things again. I'm figuring out the general workflow with building and running and stuff. I want to investigate the scene object so I'm adding print statements to see what its values are. 

## 12/5/2026 23:07
I changed 
```
for (const auto& v : config["SCENE"]["VERTICES"]) {
        glm::vec3 vertex(v[0],v[1],v[2]);
        scene.vertices.push_back(vertex);
    }
``` 
to 
``` 
for (const auto& v : config["SCENE"]["VERTICES"]) {
        glm::vec3 vertex(
            v[0].get<float>(), 
            v[1].get<float>(), 
            v[2].get<float>());
        scene.vertices.push_back(vertex);
    }
``` 
and now the program takes every vertex in the config file and prints them correctly, but the program now crashes after a second or two. I must figure out what is causing this.

## 12/5/2026 23:32
Using print statements I narrowed the problem down to these two lines: 
```
        for (auto& th : threads) th.join();
        state.iterations++;
```
The second line is just my counter for path tracing passes. This should be fine, so it might be a thread issue. 

## 13/5/2026 0:34
The issue has been found. The program assumes there is at least one triangle at all times. At the start of calculatePixel() is accesses triangles[0], but there must be nothing there. I added the below to the start of calculatePixel() and now the program runs again, but no longer displays a triangle. 
```
 // --- Empty triangles list protection ---
    if (state.scene->triangles.empty()) {
        r = 0;
        g = 0;
        b = 0;
        return;
    }
```
I also added the below code at the end of calculatePixel() because if denom is 0 or close to 0, dividing by denom will cause issues. 
```
if (std::abs(denom) < 1e-6f) {
        r = 0;
        g = 0;
        b = 0;
        return;
    }
```

## 5/10/2026 1:42
Note on barycentric coordinates and ray-triangle intersection:  
To calculate a ray-triangle intersection in 3D space, you can use one of two primary methods: the classic Geometric Method (which splits the problem into ray-plane intersection and an inside-outside test) or the highly optimized Moller-Trumbore intersection Algorithm (which solves for barycentric coordinates directly without needing the plane equation).  
### Method 1: The Moller-Trumbore Algorithm  
This is the industry standard because it is fast, highly efficient, and bypasses the need to precompute or store the triangle's plane equation. It translates the ray parameter t and the triangle's barycentric coordinates (u,v) into a linear system via Cramer's Rule.  
### Method 2: The Geometric Method  
This formulation splits the process logically into two distinct geometrical puzzles: computing where the ray crosses the triangle's flat plane, and testing if that specific coordinate sits inside the perimeter bounds.  

## 5/10/2026 2:12
I added a loop for every triangle to calculatePixel() so now every triangle will be rendered, instead of just the first one. Now I must implement the colours, then fix(remove) the scaling to fit triangles on the screen.  

## 5/10/2026 2:25
I've implemented the colours, so now they render correctly. In the materials colours are currently being represented by float values between 0 and 1 in albedo, but the rendering uses ints from 0 to 255. I might change the albedo to use 0-255 instead.  

## 5/10/2026 19:42
Changed colour values in materials in config file to 0-1 floats rather than 0-255 ints. It is best to use 0-1 floats throughout, except for when outputting at the end. 0-255 is best there.  

## 5/10/2026 22:12
Changed the normal value in the Triangle struct to an int so it is an index for the normals vector in the Scene object, instead of a unique vec3.  

## 5/10/2026 23:03
Removed the ID field from the materials in the config file as it is uneccessary. The position in the array is the materials identifier.  

## 6/10/2026 2:52
I've attempted to add full config file support. I think it was all working except the materials, then I tried to add materials and now the program is broken. Crashes on launch. Must fix.  

## 6/10/2026 20:09
The issue was with the config file containing different values in the materials to what the main file was expecting. I made the two the same and now it works. It renders every triangle in the config file. I may have to change what values are in there, depending on what I need for the rendering.  

## 7/10/2026 21:46
I'm working on the ray calculations now. I seem to have the correct formula for converting from camera space vector to world space:
```
glm::vec3 rayWorld = 
    rayCamera.x * state.camera.right
  + rayCamera.y * state.camera.up
  + rayCamera.z * state.camera.forward;
rayWorld = glm::normalize(rayWorld);
```
I had a line written out dividing the FOV by the number of pixels, but then realized that the closer to each edge of the screen you go, the less degrees each pixel gets. It is not constant. 

## 8/11/2026 21:56
I added some interactivity in the form of button detection moving the first vertex in the vertex list. One triangle uses this vertex and I can see it moving, however it moves in the wrong direction (up and down are currently implemented). I'm printing the coordinate values and they seem to be changing correctly, but the triangle actually being shown is moving in the wrong direction, so something is wrong with the rendering, it seems.  
Also, I implemented resetting of the pixel colour value accumulation, so when something moves, the previously calculated values are discarded and the iterations number is reset to 0. This prevents "ghosting". 

## 8/11/2026 22:13
I changed the OppY definition from 
```
float OppY = halfHeight - (y + 0.5f);
```
to 
```
float OppY = (y + 0.5f) - halfHeight;
```
This has corrected the orientation of the image, and the vertex now moves in the correct direction. However, the original definition is the mathematically correct one, and the change is a workaround for inconsistent direction conventions between world-space and screen-space, I think. I would like to fix that issue rather than use a workaround which might cause issues in the future.  

There are three different coordinate systems in the path tracer:
 - World space: Where objects exist in the scene/physically. 
 - Camera space: Where directions are relative to the camera. 
 - Image space: Where pixels are located on the screen. 
The conventions should be:
```
Coordinate System      Positive X      Positive Y      Positive Z
World space            Right           Up              Forward
Camera space           Right           Up              Forward
Image space            Right           Down            Into image
```

## 8/11/2026 22:27
ChatGPT is recommending I flip the image in the fragment shader. This is because OpenGL may go from the bottom up, whereas DirectX and my path-tracer go from the top down. Current fragment shader: 
```
const char* fragmentShaderSource = R"(
#version 330 core
in vec2 TexCoord;
out vec4 FragColor;
uniform sampler2D screenTex;
void main() {
    FragColor = texture(screenTex, TexCoord);
}
)";
```
New fragment shader: 
```
const char* fragmentShaderSource = R"(
#version 330 core
in vec2 TexCoord;
out vec4 FragColor;
uniform sampler2D screenTex;
void main() {
    vec2 flippedUV = vec2(TexCoord.x, 1.0 - TexCoord.y);
    FragColor = texture(screenTex, flippedUV);
}
)";
```
With these changes, everything is still displaying correctly. Strange though that I believe it was correct before, and only went upside down today. It may have always been upside down. 

## 8/11/2026 23:26
While trying to add functionality for moving the camera, I noticed that flipping the image in the shader has flipped the FPS text. I must fix this. 

## 8/11/2026 23:31
I went back to the original frag shader and changed:
```
int i = (y * width + x) * 3;
```
in renderChunk() to:
```
int flippedY = state.height - 1 - y;
int i = (flippedY * width + x) * 3;
```
This has fixed the issue. 

## 14/11/2026 20:26
I have an idea for the rotation of the camera. Vectors should be able to be converted to degrees or radians. 

## 16/11/2026 09:04
Disregard the previous correspondence. Quaternions. 

## 16/11/2026 10:51
I'm currently looking at shading triangle faces based on their normals. 

## 16/11/2026 13:03
I must look into the triangle normals. If they are not already being stored and properly assigned, I might have them computed for each triangle when the program starts, and store them properly, either in the normals list or in the triangle itself. 

## 18/11/2026 18:14
I'm using a cross product calculation to calculate the normals of the triangles, taking the anticlockwise vertex listing into account. This will make supporting backface culling in the future easy. 

## 18/11/2026 19:08
I've set the colour values to be multiplied by the cross product of the normal of the triangle and the camera position. Moving the camera causes the triangles to change brightness. This shows that the cross product is working, but perhaps not quite correctly. I'm now going to make more triangles with more extreme angles and set the referenceVector to a random downward vector. 