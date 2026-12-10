#ifndef MY_COMPUTER_ENGINE_H_
#define MY_COMPUTER_ENGINE_H_

#include <stdbool.h>
#include "rvk.h"

#define GLFW_INCLUDE_NONE
#include "GLFW/glfw3.h"
#include "raymath.h"

#define NOB_STRIP_PREFIX
#include "../../nob.h"

/////////////////////////////////////////////
/* Color */
/////////////////////////////////////////////
#define LIGHTGRAY  (Color){ 200, 200, 200, 255 }
#define GRAY       (Color){ 130, 130, 130, 255 }
#define DARKGRAY   (Color){ 80, 80, 80, 255 }
#define YELLOW     (Color){ 253, 249, 0, 255 }
#define GOLD       (Color){ 255, 203, 0, 255 }
#define ORANGE     (Color){ 255, 161, 0, 255 }
#define PINK       (Color){ 255, 109, 194, 255 }
#define RED        (Color){ 230, 41, 55, 255 }
#define MAROON     (Color){ 190, 33, 55, 255 }
#define GREEN      (Color){ 0, 228, 48, 255 }
#define LIME       (Color){ 0, 158, 47, 255 }
#define DARKGREEN  (Color){ 0, 117, 44, 255 }
#define SKYBLUE    (Color){ 102, 191, 255, 255 }
#define BLUE       (Color){ 0, 121, 241, 255 }
#define DARKBLUE   (Color){ 0, 82, 172, 255 }
#define PURPLE     (Color){ 200, 122, 255, 255 }
#define VIOLET     (Color){ 135, 60, 190, 255 }
#define DARKPURPLE (Color){ 112, 31, 126, 255 }
#define BEIGE      (Color){ 211, 176, 131, 255 }
#define BROWN      (Color){ 127, 106, 79, 255 }
#define DARKBROWN  (Color){ 76, 63, 47, 255 }
#define WHITE      (Color){ 255, 255, 255, 255 }
#define BLACK      (Color){ 0, 0, 0, 255 }
#define BLANK      (Color){ 0, 0, 0, 0 }
#define MAGENTA    (Color){ 255, 0, 255, 255 }

typedef struct {
    Vector3 min, max;
} AABB; // TODO: what uses this?

typedef struct {
    Vector2 min, max;
} AABB_2D; // TODO: what uses this?

typedef struct Color {
    unsigned char r;
    unsigned char g;
    unsigned char b;
    unsigned char a;
} Color;

uint32_t color_to_uint32_t(Color color);
Color uint32_t_to_color(uint32_t rgba);
Color color_from_hsv(float hue, float saturation, float value);

typedef struct {
    float x, y, z;
    uint32_t color;
} Point; // TODO: what uses this?

/////////////////////////////////////////////
/* input structure */
/////////////////////////////////////////////
typedef enum {
    KEY_NULL            = 0,
    KEY_APOSTROPHE      = 39,
    KEY_COMMA           = 44,
    KEY_MINUS           = 45,
    KEY_PERIOD          = 46,
    KEY_SLASH           = 47,
    KEY_ZERO            = 48,
    KEY_ONE             = 49,
    KEY_TWO             = 50,
    KEY_THREE           = 51,
    KEY_FOUR            = 52,
    KEY_FIVE            = 53,
    KEY_SIX             = 54,
    KEY_SEVEN           = 55,
    KEY_EIGHT           = 56,
    KEY_NINE            = 57,
    KEY_SEMICOLON       = 59,
    KEY_EQUAL           = 61,
    KEY_A               = 65,
    KEY_B               = 66,
    KEY_C               = 67,
    KEY_D               = 68,
    KEY_E               = 69,
    KEY_F               = 70,
    KEY_G               = 71,
    KEY_H               = 72,
    KEY_I               = 73,
    KEY_J               = 74,
    KEY_K               = 75,
    KEY_L               = 76,
    KEY_M               = 77,
    KEY_N               = 78,
    KEY_O               = 79,
    KEY_P               = 80,
    KEY_Q               = 81,
    KEY_R               = 82,
    KEY_S               = 83,
    KEY_T               = 84,
    KEY_U               = 85,
    KEY_V               = 86,
    KEY_W               = 87,
    KEY_X               = 88,
    KEY_Y               = 89,
    KEY_Z               = 90,
    KEY_LEFT_BRACKET    = 91,
    KEY_BACKSLASH       = 92,
    KEY_RIGHT_BRACKET   = 93,
    KEY_GRAVE           = 96,
    KEY_SPACE           = 32,
    KEY_ESCAPE          = 256,
    KEY_ENTER           = 257,
    KEY_TAB             = 258,
    KEY_BACKSPACE       = 259,
    KEY_INSERT          = 260,
    KEY_DELETE          = 261,
    KEY_RIGHT           = 262,
    KEY_LEFT            = 263,
    KEY_DOWN            = 264,
    KEY_UP              = 265,
    KEY_PAGE_UP         = 266,
    KEY_PAGE_DOWN       = 267,
    KEY_HOME            = 268,
    KEY_END             = 269,
    KEY_CAPS_LOCK       = 280,
    KEY_SCROLL_LOCK     = 281,
    KEY_NUM_LOCK        = 282,
    KEY_PRINT_SCREEN    = 283,
    KEY_PAUSE           = 284,
    KEY_F1              = 290,
    KEY_F2              = 291,
    KEY_F3              = 292,
    KEY_F4              = 293,
    KEY_F5              = 294,
    KEY_F6              = 295,
    KEY_F7              = 296,
    KEY_F8              = 297,
    KEY_F9              = 298,
    KEY_F10             = 299,
    KEY_F11             = 300,
    KEY_F12             = 301,
    KEY_LEFT_SHIFT      = 340,
    KEY_LEFT_CONTROL    = 341,
    KEY_LEFT_ALT        = 342,
    KEY_LEFT_SUPER      = 343,
    KEY_RIGHT_SHIFT     = 344,
    KEY_RIGHT_CONTROL   = 345,
    KEY_RIGHT_ALT       = 346,
    KEY_RIGHT_SUPER     = 347,
    KEY_KB_MENU         = 348,
    KEY_KP_0            = 320,
    KEY_KP_1            = 321,
    KEY_KP_2            = 322,
    KEY_KP_3            = 323,
    KEY_KP_4            = 324,
    KEY_KP_5            = 325,
    KEY_KP_6            = 326,
    KEY_KP_7            = 327,
    KEY_KP_8            = 328,
    KEY_KP_9            = 329,
    KEY_KP_DECIMAL      = 330,
    KEY_KP_DIVIDE       = 331,
    KEY_KP_MULTIPLY     = 332,
    KEY_KP_SUBTRACT     = 333,
    KEY_KP_ADD          = 334,
    KEY_KP_ENTER        = 335,
    KEY_KP_EQUAL        = 336,
    KEY_BACK            = 4,
    KEY_MENU            = 82,
    KEY_VOLUME_UP       = 24,
    KEY_VOLUME_DOWN     = 25 
} Keyboard_Key;

typedef enum {
    MOUSE_BUTTON_LEFT    = 0,
    MOUSE_BUTTON_RIGHT   = 1,
    MOUSE_BUTTON_MIDDLE  = 2,
    MOUSE_BUTTON_SIDE    = 3,
    MOUSE_BUTTON_EXTRA   = 4,
    MOUSE_BUTTON_FORWARD = 5,
    MOUSE_BUTTON_BACK    = 6,
} Mouse_Button;

typedef enum {
    GAMEPAD_BUTTON_UNKNOWN = 0,
    GAMEPAD_BUTTON_LEFT_FACE_UP,
    GAMEPAD_BUTTON_LEFT_FACE_RIGHT,
    GAMEPAD_BUTTON_LEFT_FACE_DOWN,
    GAMEPAD_BUTTON_LEFT_FACE_LEFT,
    GAMEPAD_BUTTON_RIGHT_FACE_UP,
    GAMEPAD_BUTTON_RIGHT_FACE_RIGHT,
    GAMEPAD_BUTTON_RIGHT_FACE_DOWN,
    GAMEPAD_BUTTON_RIGHT_FACE_LEFT,
    GAMEPAD_BUTTON_LEFT_TRIGGER_1,
    GAMEPAD_BUTTON_LEFT_TRIGGER_2,
    GAMEPAD_BUTTON_RIGHT_TRIGGER_1,
    GAMEPAD_BUTTON_RIGHT_TRIGGER_2,
    GAMEPAD_BUTTON_MIDDLE_LEFT,
    GAMEPAD_BUTTON_MIDDLE,
    GAMEPAD_BUTTON_MIDDLE_RIGHT,
    GAMEPAD_BUTTON_LEFT_THUMB,
    GAMEPAD_BUTTON_RIGHT_THUMB
} Gamepad_Button;

typedef enum {
    GAMEPAD_AXIS_LEFT_X        = 0,
    GAMEPAD_AXIS_LEFT_Y        = 1,
    GAMEPAD_AXIS_RIGHT_X       = 2,
    GAMEPAD_AXIS_RIGHT_Y       = 3,
    GAMEPAD_AXIS_LEFT_TRIGGER  = 4,
    GAMEPAD_AXIS_RIGHT_TRIGGER = 5
} Gamepad_Axis;

/////////////////////////////////////////////
/* window */
/////////////////////////////////////////////
typedef struct {
    uint32_t width, height;
    GLFWwindow *window;
} Window;

bool init_window(int width, int height, char *title);
void close_window();
bool window_should_close();
Window get_window();
void begin_drawing(Color color);
void end_drawing();
void begin_render_pass(Color color);
void end_render_pass();

/////////////////////////////////////////////
/* time */
/////////////////////////////////////////////
void begin_timer();
void end_timer();
double get_time();
double get_frame_time();
void set_target_fps(int fps);
void log_fps();
int get_fps();
int get_avg_fps();
float get_avg_frame_time();

/////////////////////////////////////////////
/* camera */
/////////////////////////////////////////////
typedef struct {
    Vector3 position;
    Vector3 target;
    Vector3 up;
    float fovy;
} Camera;

void begin_mode_3D(Camera camera);
void end_mode_3D();
void update_camera_free(Camera *camera);

/////////////////////////////////////////////
/* vulkan */
/////////////////////////////////////////////
typedef struct {
    Rvk_Device device;
    Rvk_Swapchain swapchain;
    VkInstance instance;
    VkSurfaceKHR surface;
    VkDescriptorPool pool;
} Vulkan_Context;

Vulkan_Context get_vulkan_context();

typedef struct {
    uint32_t img_idx;

    struct {
        double curr;
        double prev;
        double update;
        double draw;
        double frame;
        double target;
        size_t frame_count;
    } time;
} Frame_Context;

Frame_Context get_frame_context();
VkFramebuffer get_current_frame_buffer();
VkCommandBuffer get_command_buffer();
void set_viewport_scissor();
void wait_idle();

/////////////////////////////////////////////
/* matrix */
/////////////////////////////////////////////
void push_matrix();
void pop_matrix();
void scale(float x, float y, float z);
void translate(float x, float y, float z);
Matrix calc_projection(Camera camera);
Matrix get_projection();
Matrix get_view();
Matrix get_model();
Matrix get_mvp();
void matrix_cat(Matrix m);
void rotate_x(float angle);
void rotate_y(float angle);
void rotate_z(float angle);

/////////////////////////////////////////////
/* input */
/////////////////////////////////////////////
bool is_key_pressed(int key);
bool is_key_down(int key);
bool is_gamepad_button_pressed(int button);
void poll_input_events(); // called by end_drawing

/////////////////////////////////////////////
/* text */
/////////////////////////////////////////////
#define CHAR_COUNT 96
#define FIRST_CHAR 32

typedef struct {
   unsigned short x0, y0, x1, y1;
   float x_offset, y_offset, x_advance;
} Glyph;

typedef struct {
    float height;
    int bitmap_width;
    int bitmap_height;
    uint8_t *bitmap;
    Glyph glyphs[CHAR_COUNT]; // ASCII 32..126 is 95 glyphs
} Font;

Font load_font(const char *file_path, int font_height);
void unload_font(Font font);
void draw_text_at_base(const char *text, size_t text_len, int x, int y, Color color);
void draw_text_at_base_ex(Font font, const char *text, size_t text_len, int x, int y, Color color);
int measure_text(const char *text, size_t text_len);
int measure_text_ex(Font font, const char *text, size_t text_len);
void draw_fps();

/////////////////////////////////////////////
/* texture */
/////////////////////////////////////////////
typedef enum {
    IMAGE_TYPE_UNORM,
    IMAGE_TYPE_SRGB,
} Image_Type;

typedef struct {
    Image_Type type;
    int width, height;
    void *data;
} Image;

Image load_image(const char *file_path);

typedef struct {
    Rvk_Texture texture;
    VkDescriptorSet ds;
    int width, height;
} Texture_2D;

Texture_2D load_texture(const char *file_name);
void unload_texture(Texture_2D texture);
Rvk_Texture load_rvk_texture_from_image(Image image);
Rvk_Texture load_rvk_texture(int width, int height, VkFormat format);
Rvk_Texture load_rvk_texture_with_data(int width, int height, VkFormat format, void *data);
void destroy_rvk_texture(Rvk_Texture texture);
VkDescriptorSet create_primitive_2D_texture_ds(Rvk_Texture texture);

/////////////////////////////////////////////
/* 2D drawing basics */
/////////////////////////////////////////////
typedef enum {
    SHAPE_2D_CIRCLE,
    SHAPE_2D_RECTANGLE,
    SHAPE_2D_RECTANGLE_ROUNDED,
    SHAPE_2D_COUNT,
} Shape_2D;

void draw_rectangle(int x, int y, int width, int height, Color color);
void draw_rectangle_rounded(int x, int y, int width, int height, int radius, Color color);
void draw_rectangle_rounded_texture(Texture_2D texture, int x, int y, int width, int height, int radius);
void draw_circle(int x, int y, int radius, Color color);

/////////////////////////////////////////////
/* 3D Model/Animation structures */
/////////////////////////////////////////////
typedef enum {
    ATTRIBUTE_NORMAL,
    ATTRIBUTE_UV,
    ATTRIBUTE_TANGET,
    ATTRIBUTE_COLOR,
    ATTRIBUTE_BONE_INDEX,
    ATTRIBUTE_WEIGHT,
    ATTRIBUTE_COUNT,
} Attribute_Mask;

typedef enum {
    MATERIAL_NO_TEXTURES,
    MATERIAL_ALBEDO,
    MATERIAL_METALLIC_ROUGHNESS,
    MATERIAL_NORMAL,
    MATERIAL_MASK_COUNT,
} Material_Mask;

typedef struct {
    struct {
        struct { Vector3 *items; size_t count; size_t capacity;} positions;
        struct {uint32_t *items; size_t count; size_t capacity;} indices;
        struct { Vector3 *items; size_t count; size_t capacity;} normals;
        struct { Vector2 *items; size_t count; size_t capacity;} uvs;
        struct { Vector4 *items; size_t count; size_t capacity;} tangets;
        struct {uint32_t *items; size_t count; size_t capacity;} colors;
        struct {uint16_t *items; size_t count; size_t capacity;} bone_indices;
        struct { float   *items; size_t count; size_t capacity;} weights;
        struct { Vector3 *items; size_t count; size_t capacity;} anim_positions;
        struct { Vector3 *items; size_t count; size_t capacity;} anim_normals;
    } cpu;

    struct {
        uint32_t mask;
        Color color;
        size_t albedo_image_index;
        size_t metallic_roughness_image_index;
        size_t normal_image_index;
    } material;

    struct {
        uint32_t mask;
        Rvk_Buffer index;
        Rvk_Buffer vertex;
        Rvk_Buffer normal;
        Rvk_Buffer uv;
        Rvk_Buffer tanget;
        Rvk_Buffer color;
        Rvk_Buffer bone_index;
        Rvk_Buffer weight;
        Rvk_Buffer staging_vertex;
        Rvk_Buffer staging_normal;
        VkDescriptorSet ds;
    } gpu;
} Mesh;

typedef struct {
    Vector3 translation;
    Quaternion rotation;
    Vector3 scale;
} Transform;

typedef struct {
    Transform *items;
    size_t count;
    size_t capacity;
} Transforms;

typedef struct {
    char name[32];
    int parent;
    Transform bind_pose;
    Transform curr_pose;
    Matrix matrix;
} Bone;

typedef struct { Bone *items; size_t count; size_t capacity; } Bones;

typedef struct {
    struct {Mesh         *items; size_t count; size_t capacity;} meshes;
    struct {Rvk_Texture  *items; size_t count; size_t capacity;} textures;
    struct {Image        *items; size_t count; size_t capacity;} images;

    /* if data isn't available we will use phony data so that the shader is happy */
    struct {
        Rvk_Texture texture;
        Rvk_Buffer buffer;
        Image image;
        uint32_t data;
    } phony;

    Bones bones;
} Model;

typedef Transforms Key_Frame;

typedef struct {
    Key_Frame *items;
    size_t count;
    size_t capacity; 
} Key_Frames;

typedef struct {
    char name[32];
    size_t bone_count;
    Key_Frames key_frames;
} Model_Animation;

typedef struct { Model_Animation *items; size_t count; size_t capacity; } Model_Animations;

/////////////////////////////////////////////
/* 3D Model */
/////////////////////////////////////////////
Model load_model_obj(const char *file_path);
Model load_model_obj_into_memory(const char *file_path);
Model load_model_gltf(const char *file_path);
Model load_model_gltf_into_memory(const char *file_path);
Model_Animations load_model_animations_gltf(const char *file_path);
void update_model_animation(Model model, Model_Animation anim, float frame);
void update_model_animation_ex(Model model, Model_Animation anim0, float frame0, Model_Animation anim1, float frame1, float blend);
void load_model_gpu(Model *model);
void unload_model(Model model);
void draw_model(Model model);
void draw_mesh(Mesh mesh);
void draw_mesh_no_culling(Mesh mesh);
void set_standard_light_pos(Vector3 v);

typedef enum {
    SHAPE_3D_CUBE,
    SHAPE_3D_TETRAHEDRON,
    SHAPE_3D_QUAD,
    SHAPE_3D_TRIANGLE,
    SHAPE_3D_COUNT,
} Shape_3D;

void draw_shape_3D(Shape_3D shape);
Model get_standard_shapes();
Mesh get_standard_shape();

/////////////////////////////////////////////
/* buffer */
/////////////////////////////////////////////
Rvk_Buffer create_vertex_buffer(size_t size, void *vertices);
Rvk_Buffer create_index_buffer(size_t size, void *indices);
Rvk_Buffer create_mapped_staging_buffer(size_t size);
Rvk_Buffer create_mapped_uniform_buffer(size_t size);
Rvk_Buffer create_mapped_compute_buffer(size_t size);
Rvk_Buffer create_compute_buffer(size_t size);
Rvk_Buffer create_compute_buffer_with_data(size_t size, void *data);
void destroy_buffer(Rvk_Buffer buff);

/////////////////////////////////////////////
/* shader general */
/////////////////////////////////////////////
VkPipelineShaderStageCreateInfo load_compute_shader(const char *file_path, String_Builder *sb);
void unload_shader(VkPipelineShaderStageCreateInfo ci);

/////////////////////////////////////////////
/* pipeline general */
/////////////////////////////////////////////
Rvk_Pipeline create_triangle_rvk_pipeline(const char *vert_shader, const char *frag_shader, VkPipelineLayout layout, VkPipelineVertexInputStateCreateInfo vert_input);
Rvk_Pipeline create_triangle_blend_rvk_pipeline(const char *vert_shader, const char *frag_shader, VkPipelineLayout layout, VkPipelineVertexInputStateCreateInfo vert_input);
void destroy_pipeline(Rvk_Pipeline pipeline);
void bind_graphics_pipeline(VkPipeline pl); // TODO: where is this used?

/////////////////////////////////////////////
/* audio */
/////////////////////////////////////////////
typedef struct Audio_Buffer Audio_Buffer;

typedef struct {
    Audio_Buffer *buffer;
    uint32_t sample_rate;
    uint32_t sample_size;
    uint32_t channels;
} Audio_Stream;

typedef struct {
    Audio_Stream stream;
    uint32_t frame_count;
} Sound;

typedef struct {
    Audio_Stream stream;
    uint32_t frame_count;
    bool looping;
    void *data;
} Music;

void init_audio_device(void);
void close_audio_device(void);

Sound load_sound(const char *file_path); // use sound if < 10 seconds
void unload_sound(Sound sound);
void play_sound(Sound sound);
void stop_sound(Sound sound);
void pause_sound(Sound sound);
void resume_sound(Sound sound);
bool is_sound_playing(Sound sound);
void set_sound_volume(Sound sound, float volume); // range 0 - 1.0
void set_sound_pitch(Sound sound, float pitch);   // range 0 - 1.0
void set_sound_pan(Sound sound, float pan);       // -1 = left, 0 = center, +1 = right

Music load_music_stream(const char *file_path); // use music if > 10 seconds
void unload_music_stream(Music music);
void play_music_stream(Music music);
void stop_music_stream(Music music);
void update_music_stream(Music music);
void pause_music_stream(Music music);
void resume_music_stream(Music music);
void set_music_volume(Music music, float volume);

#endif // MY_COMPUTER_ENGINE_H_
