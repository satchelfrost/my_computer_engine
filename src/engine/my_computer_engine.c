#include "../my_computer_engine.h"

#ifdef VULKAN_VALIDATION_ON
    #define VK_VALIDATION 1
#else
    #define VK_VALIDATION 0
#endif

#include "../external/stb_truetype.h"
#include "../external/stb_image.h"

/* engine modules (note: must update nob.c) */
#include "gltf_loader.c"
#include "obj_loader.c"
#include "geometry.c"
#include "audio.c"

#define CLAMP(val, min, max) ((val) < (min)) ? (min) : (((val) > (max)) ? (max) : (val))

#ifndef Z_NEAR
    #define Z_NEAR 0.1
#endif
#ifndef Z_FAR
    #define Z_FAR 500.0
#endif

#ifndef DEFAULT_BITMAP_WIDTH
    #define DEFAULT_BITMAP_WIDTH 400
#endif
#ifndef DEFAULT_BITMAP_HEIGHT
    #define DEFAULT_BITMAP_HEIGHT 400
#endif

#define FPS_CAPTURE_FRAMES_COUNT 30

#ifndef DEFAULT_FONT_SIZE
    #define DEFAULT_FONT_SIZE 42
#endif

#define IMAGE_WORKGROUP_SIZE 16.0f
#define POINT_WORKGROUP_SIZE 1024.0f
#define POINTS_PER_BATCH (1<<22)

static struct {
    const char **items;
    size_t count;
    size_t capacity;
} layers = {0};

static struct {
    const char **items;
    size_t count;
    size_t capacity;
} instance_exts = {0};

static struct {
    const char **items;
    size_t count;
    size_t capacity;
} device_exts = {0};

static Vulkan_Context vk_ctx = {0};
static Frame_Context frame_ctx = {0};

#define MAX_MAT_STACK 1024 * 1024
static Matrix mat_stack[MAX_MAT_STACK];
static size_t mat_stack_p = 0;

static struct {
    Matrix view;
    Matrix proj;
} matrices = {0};

static Camera current_camera = {0};

typedef enum {
    DS_LAYOUT_DRAW_MODEL,
    DS_LAYOUT_TEXT,
    DS_LAYOUT_PRIMITIVE_2D_TEXTURE,
    DS_LAYOUT_COUNT,
} Descriptor_Set_Name;

typedef enum {
    PIPELINE_DRAW_MODEL_CCW,
    PIPELINE_DRAW_MODEL_NO_CULLING,
    PIPELINE_TEXT,
    PIPELINE_PRIMITIVE_2D,
    PIPELINE_PRIMITIVE_2D_TEXTURE,
    PIPELINE_COUNT,
} Pipeline_Name;

enum {
    EYE_LEFT,
    EYE_RIGHT,
    EYE_COUNT,
};

static struct {
    VkDescriptorSetLayout ds_layouts[DS_LAYOUT_COUNT];
    Rvk_Pipeline pipelines[PIPELINE_COUNT];

    struct {
        struct {
            Rvk_Buffer buffer;
            struct {
                float16 proj[EYE_COUNT];
                float16 view[EYE_COUNT];
                Vector4 light_pos;
                Vector4 view_pos;
            } data;
        } uniform;
        struct {
            float16 model;
            uint32_t color;
            uint32_t attribute_mask;
            uint32_t material_mask;
        } push_const;
    } draw_model;

    struct {
        VkDescriptorSet ds;
        Rvk_Texture bitmap;
        Font default_font;
        String_Builder sb;
        struct {
            int x;
            int y;
            int x0;
            int y0;
            int x1;
            int y1;
            uint32_t color;
            int window_width;
            int window_height;
        } push_const;
    } text;

    struct {
        struct {
            int shape_2D;
            int x;
            int y;
            int width;
            int height;
            int radius;
            int window_width;
            int window_height;
            uint32_t color;
        } push_const;
    } primitive_2D;

    struct {
        struct {
            int x;
            int y;
            int width;
            int height;
            int radius;
            uint32_t window_width;
            uint32_t window_height;
        } push_const;
    } primitive_2D_texture;

    Model shapes_3D;

    struct {
        bool disable_render_pass;
    } options;
} standard = {0};

#define MAX_KEYBOARD_KEYS 512
#define MAX_KEY_PRESSED_QUEUE 16
#define MAX_CHAR_PRESSED_QUEUE 16
#define CAMERA_MOVE_SPEED 10.0f
#define CAMERA_MOUSE_MOVE_SENSITIVITY 5.0f
#define CAMERA_ROT_SENSITIVITY 0.1f
#define GAMEPAD_ROT_SENSITIVITY 1.0f
#define MAX_MOUSE_BUTTONS 8
#define MAX_GAMEPAD_BUTTONS 32
#define MAX_GAMEPAD_AXIS 8
#define FPS_CAPTURE_FRAMES_COUNT 30
#define FPS_AVERAGE_TIME_SECONDS 0.5f
#define FPS_STEP (FPS_AVERAGE_TIME_SECONDS/FPS_CAPTURE_FRAMES_COUNT)
#define DEAD_ZONE 0.25f

struct {
    int exit_key;
    char curr_key_state[MAX_KEYBOARD_KEYS];
    char prev_key_state[MAX_KEYBOARD_KEYS];
    char key_repeat_in_frame[MAX_KEYBOARD_KEYS];
    int key_pressed_queue[MAX_KEY_PRESSED_QUEUE];
    int key_pressed_queue_count;
    int char_pressed_queue[MAX_CHAR_PRESSED_QUEUE];
    int char_pressed_queue_count;
} keyboard;

struct {
    Vector2 prev_pos;
    Vector2 curr_pos;
    Vector2 curr_wheel_move;
    Vector2 prev_wheel_move;
    char curr_button_state[MAX_MOUSE_BUTTONS];
    char prev_button_state[MAX_MOUSE_BUTTONS];
} mouse;

struct {
    float axis_state[MAX_GAMEPAD_AXIS];
    char curr_button_state[MAX_GAMEPAD_BUTTONS];
    char prev_button_state[MAX_GAMEPAD_BUTTONS];
    int last_button_pressed;
} gamepad;

static Window window = {0};

static void key_callback(GLFWwindow *window, int key, int scancode, int action, int mods);
static void mouse_cursor_pos_callback(GLFWwindow *window, double x, double y);
static void mouse_button_callback(GLFWwindow *window, int button, int action, int mods);
static void mouse_scroll_callback(GLFWwindow *window, double x_offset, double y_offset);
void init_standard_rendering();
void resolve_image();

// TODO: returning true really doesn't make sense, either a window is created or not
bool init_window(int width, int height, char *title)
{
    /* initialize glfw and window */
    glfwInit();
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
    window.window = glfwCreateWindow(width, height, title, NULL, NULL);
    glfwSetKeyCallback(window.window, key_callback);
    glfwSetMouseButtonCallback(window.window, mouse_button_callback);
    glfwSetCursorPosCallback(window.window, mouse_cursor_pos_callback);
    glfwSetScrollCallback(window.window, mouse_scroll_callback);
    window.width  = width;
    window.height = height;

    VkDebugUtilsMessengerCreateInfoEXT debug_messenger_ci = r_get_debug_messenger_info();

    VkApplicationInfo app_info = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName = "my computer",
        .applicationVersion = VK_MAKE_VERSION(0, 0, 1),
        .pEngineName = "my computer engine",
        .engineVersion = VK_MAKE_VERSION(0, 0, 1),
        .apiVersion = VK_API_VERSION_1_3,
    };

    if (VK_VALIDATION) {
        da_append(&instance_exts, "VK_EXT_debug_utils");
        da_append(&layers, "VK_LAYER_KHRONOS_validation");
    }

    uint32_t req_ext_count = 0;
    const char **req_inst_exts = glfwGetRequiredInstanceExtensions(&req_ext_count);
    for (uint32_t i = 0; i < req_ext_count; i++) da_append(&instance_exts, req_inst_exts[i]);

    /* create vulkan instance (w/ or w/o validation layers i.e. VK_VALIDATION = 1/0) */
    if (!vk_create_instance(NULL, &vk_ctx.instance,
                            .pNext = (VK_VALIDATION) ? &debug_messenger_ci : NULL,
                            .ppEnabledLayerNames = layers.items,
                            .enabledLayerCount = layers.count,
                            .ppEnabledExtensionNames = instance_exts.items,
                            .enabledExtensionCount = instance_exts.count,
                            .pApplicationInfo = &app_info)) return false;

    /* create the vulkan surface */
    if (!RVK(glfwCreateWindowSurface(vk_ctx.instance, window.window, NULL, &vk_ctx.surface))) return false;

    da_append(&device_exts, "VK_KHR_swapchain");
    Rvk_Device_Config device_config = {
        .extension_count = device_exts.count,
        .extensions = device_exts.items,
        .layer_count = layers.count,
        .layers = layers.items,
    };
    vk_ctx.device = r_create_rvk_device(vk_ctx.instance, vk_ctx.surface, device_config);
    if (!vk_ctx.device.logical) return false;

    /* create swapchain */
    vk_ctx.swapchain = r_create_rvk_swapchain(vk_ctx.device, vk_ctx.surface, width, height);
    if (!vk_ctx.swapchain.handle) return false;

    vk_ctx.pool = r_create_default_descriptor_pool(vk_ctx.device.logical);

    return true;
}

void close_window()
{
    vkQueueWaitIdle(vk_ctx.device.queue);

    unload_font(standard.text.default_font);
    destroy_rvk_texture(standard.text.bitmap);
    destroy_buffer(standard.draw_model.uniform.buffer);

    for (size_t i = 0; i < PIPELINE_COUNT; i++)
        destroy_pipeline(standard.pipelines[i]);

    unload_model(standard.shapes_3D);

    for (size_t i = 0; i < DS_LAYOUT_COUNT; i++)
        vkDestroyDescriptorSetLayout(vk_ctx.device.logical, standard.ds_layouts[i], NULL);

    vkDestroyDescriptorPool(vk_ctx.device.logical, vk_ctx.pool, NULL);

    r_destroy_rvk_swapchain(vk_ctx.device.logical, vk_ctx.swapchain);
    r_destroy_rvk_device(vk_ctx.device);
    vkDestroySurfaceKHR(vk_ctx.instance, vk_ctx.surface, NULL);
    vkDestroyInstance(vk_ctx.instance, NULL);
}

bool window_should_close()
{
    bool result = (glfwGetKey(window.window, GLFW_KEY_ESCAPE) == GLFW_PRESS) || glfwWindowShouldClose(window.window);

    glfwPollEvents();

    /* wait for vulkan device to idle so that we can destroy stuff without getting validation warnings */
    if (result) {
        wait_idle();
    } else {
        r_wait_reset_fence(vk_ctx.device.logical, &vk_ctx.device.fence);
        r_acquire_next_image(vk_ctx.device.logical, vk_ctx.swapchain.handle,
                             vk_ctx.device.image_available_sem, &frame_ctx.img_idx);
        r_reset_begin_cmd_buff(vk_ctx.device.cmd_buff);
    }

    return result;
}

Window get_window()
{
    return window;
}

void begin_drawing(Color color)
{
    begin_timer();

    if (!standard.options.disable_render_pass)
        begin_render_pass(color);
} 

void end_drawing()
{
    if (!standard.options.disable_render_pass)
        end_render_pass();

    /* submit the command buffer and present when ready */
    RVK(vkEndCommandBuffer(vk_ctx.device.cmd_buff));
    r_submit(vk_ctx.device);
    r_present(vk_ctx.device.queue, vk_ctx.device.render_finished_sem, frame_ctx.img_idx, vk_ctx.swapchain.handle);

    end_timer();
    poll_input_events();
}

static void wait_time(double seconds)
{
    if (seconds <= 0) return;

    /* prepare for partial busy wait loop */
    double destination_time = get_time() + seconds;
    double sleep_secs = seconds - seconds * 0.05;

    /* for now wait time only supports linux */
#if defined(__linux__)
    struct timespec req = {0};
    time_t sec = sleep_secs;
    long nsec = (sleep_secs - sec) * 1000000000L;
    req.tv_sec = sec;
    req.tv_nsec = nsec;

    while (nanosleep(&req, &req) == -1) continue;
#endif

#if defined(_WIN32)
    Sleep((unsigned long)(sleep_secs * 1000.0));
#endif

    /* partial busy wait loop */
    while (get_time() < destination_time) {}
}

void begin_timer()
{
    frame_ctx.time.curr   = get_time();
    frame_ctx.time.prev   = (frame_ctx.time.prev == 0) ? frame_ctx.time.curr : frame_ctx.time.prev; // avoid huge time diff on first frame
    frame_ctx.time.update = frame_ctx.time.curr - frame_ctx.time.prev;
    frame_ctx.time.prev   = frame_ctx.time.curr;
}

void end_timer()
{
    frame_ctx.time.curr = get_time();
    frame_ctx.time.draw = frame_ctx.time.curr - frame_ctx.time.prev;
    frame_ctx.time.prev = frame_ctx.time.curr;
    frame_ctx.time.frame = frame_ctx.time.update + frame_ctx.time.draw;

    if (frame_ctx.time.frame < frame_ctx.time.target) {
        wait_time(frame_ctx.time.target - frame_ctx.time.frame);

        frame_ctx.time.curr = get_time();
        double wait = frame_ctx.time.curr - frame_ctx.time.prev;
        frame_ctx.time.prev = frame_ctx.time.curr;
        frame_ctx.time.frame += wait;
    }

    frame_ctx.time.frame_count++;
}

double get_frame_time()
{
    return frame_ctx.time.frame;
}

double get_time()
{
    return glfwGetTime();
}

Vulkan_Context get_vulkan_context()
{
    return vk_ctx;
}

Matrix calc_projection(Camera camera)
{
    double aspect = vk_ctx.swapchain.extent.width / (double)vk_ctx.swapchain.extent.height;
    return MatrixPerspectiveVk(camera.fovy * DEG2RAD, aspect, Z_NEAR, Z_FAR);
}

void begin_mode_3D(Camera camera)
{
    matrices.proj = calc_projection(camera);
    matrices.view = MatrixLookAt(camera.position, camera.target, camera.up);
    current_camera = camera;

    push_matrix();
}

void end_mode_3D()
{
    standard.draw_model.uniform.data.proj[0] = MatrixToFloatV(get_projection());
    standard.draw_model.uniform.data.view[0] = MatrixToFloatV(get_view());
    Vector4 cam_pos = {current_camera.position.x, current_camera.position.y, current_camera.position.z, 1.0f};
    standard.draw_model.uniform.data.view_pos = cam_pos;

    if (standard.draw_model.uniform.buffer.mapped)
        memcpy(standard.draw_model.uniform.buffer.mapped,
               &standard.draw_model.uniform.data,
               sizeof(standard.draw_model.uniform.data));

    pop_matrix();

    while (mat_stack_p > 0) {
        pop_matrix();
        r_log(RVK_WARNING, "more matrix pushes than pops");
    }
}

void push_matrix()
{
    if (mat_stack_p < MAX_MAT_STACK) {
        if (mat_stack_p) {
            mat_stack[mat_stack_p] = mat_stack[mat_stack_p - 1];
            mat_stack_p++;
        } else {
            mat_stack[mat_stack_p++] = MatrixIdentity();
        }
    } else {
        r_log(RVK_ERROR, "matrix stack overflow");
    }
}

void pop_matrix()
{
    if (mat_stack_p > 0)
        mat_stack_p--;
    else
        r_log(RVK_ERROR, "matrix stack underflow");
}

Matrix get_projection()
{
    return matrices.proj;
}

Matrix get_view()
{
    return matrices.view;
}

Matrix get_model()
{
    Matrix model = MatrixIdentity();
    if (mat_stack_p) model = mat_stack[mat_stack_p - 1];
    return model;
}

Matrix get_mvp()
{
    Matrix model = get_model();
    Matrix view_proj = MatrixMultiply(matrices.view, matrices.proj);
    return MatrixMultiply(model, view_proj);
}

VkCommandBuffer get_command_buffer()
{
    return vk_ctx.device.cmd_buff;
}

void set_viewport_scissor()
{
    r_cmd_set_viewport_scissor(vk_ctx.device.cmd_buff, vk_ctx.swapchain.extent);
}

void wait_idle()
{
    vkQueueWaitIdle(vk_ctx.device.queue);
}

Vector3 get_camera_forward(Camera *camera)
{
    return Vector3Normalize(Vector3Subtract(camera->target, camera->position));
}

Vector3 get_camera_up(Camera *camera)
{
    return Vector3Normalize(camera->up);
}

Vector3 get_camera_right(Camera *camera)
{
    Vector3 forward = get_camera_forward(camera);
    Vector3 up = get_camera_up(camera);
    return Vector3CrossProduct(forward, up);
}

void camera_move_forward(Camera *camera, float distance)
{
    Vector3 forward = get_camera_forward(camera);
    forward = Vector3Scale(forward, distance);
    camera->position = Vector3Add(camera->position, forward);
    camera->target = Vector3Add(camera->target, forward);
}

void camera_move_right(Camera *camera, float distance)
{
    Vector3 right = get_camera_right(camera);
    right = Vector3Scale(right, distance);
    camera->position = Vector3Add(camera->position, right);
    camera->target = Vector3Add(camera->target, right);
}

void camera_move_up(Camera *camera, float distance)
{
    Vector3 up = get_camera_up(camera);
    up = Vector3Scale(up, distance);
    camera->position = Vector3Add(camera->position, up);
    camera->target = Vector3Add(camera->target, up);
}

Vector2 get_mouse_delta()
{
    Vector2 delta = {
        .x = mouse.curr_pos.x - mouse.prev_pos.x,
        .y = mouse.curr_pos.y - mouse.prev_pos.y
    };
    return delta;
}

void camera_yaw(Camera *camera, float angle)
{
    Vector3 up = get_camera_up(camera);
    Vector3 target_pos = Vector3Subtract(camera->target, camera->position);
    target_pos = Vector3RotateByAxisAngle(target_pos, up, angle);
    camera->target = Vector3Add(camera->position, target_pos);
}

void camera_roll(Camera *camera, float angle)
{
    Vector3 forward = get_camera_forward(camera);
    camera->up = Vector3RotateByAxisAngle(camera->up, forward, angle);
}

void camera_pitch(Camera *camera, float angle)
{
    Vector3 right = get_camera_right(camera);
    Vector3 target_pos = Vector3Subtract(camera->target, camera->position);
    target_pos = Vector3RotateByAxisAngle(target_pos, right, angle);
    camera->target = Vector3Add(camera->position, target_pos);
}

void camera_move_to_target(Camera *camera, float delta)
{
    float distance = Vector3Distance(camera->position, camera->target);
    distance += delta;
    if (distance <= 0) distance = 0.001f;
    Vector3 forward = get_camera_forward(camera);
    camera->position = Vector3Add(camera->target, Vector3Scale(forward, -distance));
}

bool is_key_down(int key)
{
    bool down = false;

    if ((key > 0) && (key < MAX_KEYBOARD_KEYS)) {
        if (keyboard.curr_key_state[key] == 1) down = true;
    }

    return down;
}

bool is_gamepad_button_pressed(int button)
{
    bool pressed = false;

    if (button < MAX_GAMEPAD_BUTTONS) {
        if (gamepad.prev_button_state[button] == 0 && gamepad.curr_button_state[button] == 1)
            pressed = true;
    }

    return pressed;
}

bool is_gamepad_button_down(int button)
{
    bool pressed = false;

    if (button < MAX_GAMEPAD_BUTTONS) {
        if (gamepad.curr_button_state[button] == 1)
            pressed = true;
    }

    return pressed;
}

float get_gamepad_axis_movement(int axis)
{
    float value = 0;

    if (axis < MAX_GAMEPAD_AXIS && fabsf(gamepad.axis_state[axis]) > 0.1f)
        value = gamepad.axis_state[axis];

    return value;
}

int get_mouse_x()
{
    return (int)mouse.curr_pos.x;
}

int get_mouse_y()
{
    return (int)mouse.curr_pos.y;
}

bool is_mouse_button_down(int button)
{
    return mouse.curr_button_state[button] == 1;
}

float get_mouse_wheel_move()
{
    float result = 0.0f;

    if (fabsf(mouse.curr_wheel_move.x) > fabsf(mouse.curr_wheel_move.y)) result = (float)mouse.curr_wheel_move.x;
    else result = (float)mouse.curr_wheel_move.y;

    return result;
}

void update_camera_free(Camera *camera)
{
    Vector2 delta = get_mouse_delta();
    float dt = get_frame_time();

    if (is_mouse_button_down(MOUSE_BUTTON_RIGHT)) {
        camera_yaw(camera,   -delta.x*dt*CAMERA_MOUSE_MOVE_SENSITIVITY);
        camera_pitch(camera, -delta.y*dt*CAMERA_MOUSE_MOVE_SENSITIVITY);
    }

    float move_speed = CAMERA_MOVE_SPEED*dt;

    /* gamepad movement */
    float joy_x = get_gamepad_axis_movement(GAMEPAD_AXIS_RIGHT_X);
    float joy_y = get_gamepad_axis_movement(GAMEPAD_AXIS_RIGHT_Y);
    float joy_x_norm = (fabsf(joy_x) - DEAD_ZONE)/(1.0f - DEAD_ZONE);
    float joy_y_norm = (fabsf(joy_y) - DEAD_ZONE)/(1.0f - DEAD_ZONE);
    if (joy_x >  DEAD_ZONE) camera_yaw(camera,  -joy_x_norm*dt*GAMEPAD_ROT_SENSITIVITY);
    if (joy_y >  DEAD_ZONE) camera_pitch(camera,-joy_y_norm*dt*GAMEPAD_ROT_SENSITIVITY);
    if (joy_x < -DEAD_ZONE) camera_yaw(camera,   joy_x_norm*dt*GAMEPAD_ROT_SENSITIVITY);
    if (joy_y < -DEAD_ZONE) camera_pitch(camera, joy_y_norm*dt*GAMEPAD_ROT_SENSITIVITY);
    float fb = get_gamepad_axis_movement(GAMEPAD_AXIS_LEFT_Y);
    float lr = get_gamepad_axis_movement(GAMEPAD_AXIS_LEFT_X);
    float fb_norm = (fabsf(fb) - DEAD_ZONE)/(1.0f - DEAD_ZONE);
    float lr_norm = (fabsf(lr) - DEAD_ZONE)/(1.0f - DEAD_ZONE);
    if (fb <= -DEAD_ZONE) camera_move_forward(camera,  move_speed*fb_norm);
    if (lr <= -DEAD_ZONE) camera_move_right(camera,   -move_speed*lr_norm);
    if (fb >=  DEAD_ZONE) camera_move_forward(camera, -move_speed*fb_norm);
    if (lr >=  DEAD_ZONE) camera_move_right(camera,    move_speed*lr_norm);
    if (is_gamepad_button_down(GAMEPAD_BUTTON_RIGHT_TRIGGER_2)) camera_move_up(camera, move_speed/2.0f);
    if (is_gamepad_button_down(GAMEPAD_BUTTON_LEFT_TRIGGER_2))  camera_move_up(camera, -move_speed/2.0f);

    /* keyboard movement */
    if (is_key_down(KEY_LEFT_SHIFT)) move_speed *= 10.0f;
    if (is_key_down(KEY_W)) camera_move_forward(camera,  move_speed);
    if (is_key_down(KEY_A)) camera_move_right(camera,   -move_speed);
    if (is_key_down(KEY_S)) camera_move_forward(camera, -move_speed);
    if (is_key_down(KEY_D)) camera_move_right(camera,    move_speed);
    if (is_key_down(KEY_E)) camera_move_up(camera,  move_speed);
    if (is_key_down(KEY_Q)) camera_move_up(camera, -move_speed);
    if (is_key_down(KEY_LEFT))  camera_roll(camera, -CAMERA_ROT_SENSITIVITY * dt);
    if (is_key_down(KEY_RIGHT)) camera_roll(camera,  CAMERA_ROT_SENSITIVITY * dt);

    // TODO: There should be a threshold check here
    // camera_move_to_target(camera, -get_mouse_wheel_move());
}

void key_callback(GLFWwindow *window, int key, int scancode, int action, int mods)
{
    (void)scancode;
    if (key < 0) return;

    switch (action) {
    case GLFW_RELEASE: keyboard.curr_key_state[key] = 0; break;
    case GLFW_PRESS: keyboard.curr_key_state[key] = 1; break;
    case GLFW_REPEAT: keyboard.key_repeat_in_frame[key] = 1; break;
    }

    if (((key == KEY_CAPS_LOCK) && ((mods & GLFW_MOD_CAPS_LOCK) > 0)) ||
        ((key == KEY_NUM_LOCK) && ((mods & GLFW_MOD_NUM_LOCK) > 0))) keyboard.curr_key_state[key] = 1;

    if ((keyboard.key_pressed_queue_count < MAX_KEY_PRESSED_QUEUE) && (action == GLFW_PRESS)) {
        keyboard.key_pressed_queue[keyboard.key_pressed_queue_count] = key;
        keyboard.key_pressed_queue_count++;
    }

    if ((key == keyboard.exit_key) && (action == GLFW_PRESS)) glfwSetWindowShouldClose(window, GLFW_TRUE);
}

void poll_input_events()
{
    /* keyboard */
    keyboard.key_pressed_queue_count = 0;
    keyboard.char_pressed_queue_count = 0;
    for (int i = 0; i < MAX_KEYBOARD_KEYS; i++) {
        keyboard.prev_key_state[i] = keyboard.curr_key_state[i];
        keyboard.key_repeat_in_frame[i] = 0;
    }

    /* mouse */
    mouse.prev_pos = mouse.curr_pos;
    for (int i = 0; i < MAX_MOUSE_BUTTONS; i++)
        mouse.prev_button_state[i] = mouse.curr_button_state[i];
    mouse.prev_wheel_move = mouse.curr_wheel_move;
    mouse.curr_wheel_move = (Vector2){ 0.0f, 0.0f };

    /* gamepad */
    GLFWgamepadstate state = {0};
    glfwGetGamepadState(0, &state); // 0 means only one controller is supported

    /* gamepad buttons */
    for (int i = 0; i < MAX_GAMEPAD_BUTTONS; i++)
        gamepad.prev_button_state[i] = gamepad.curr_button_state[i];
    const unsigned char *buttons = state.buttons;
    for (int i = 0; buttons != NULL && i < GLFW_GAMEPAD_BUTTON_DPAD_LEFT + 1 && i < MAX_GAMEPAD_BUTTONS; i++) {
        int btn = -1;

        switch (i) {
        case GLFW_GAMEPAD_BUTTON_Y:            btn = GAMEPAD_BUTTON_RIGHT_FACE_UP;    break;
        case GLFW_GAMEPAD_BUTTON_B:            btn = GAMEPAD_BUTTON_RIGHT_FACE_RIGHT; break;
        case GLFW_GAMEPAD_BUTTON_A:            btn = GAMEPAD_BUTTON_RIGHT_FACE_DOWN;  break;
        case GLFW_GAMEPAD_BUTTON_X:            btn = GAMEPAD_BUTTON_RIGHT_FACE_LEFT;  break;
        case GLFW_GAMEPAD_BUTTON_LEFT_BUMPER:  btn = GAMEPAD_BUTTON_LEFT_TRIGGER_1;   break;
        case GLFW_GAMEPAD_BUTTON_RIGHT_BUMPER: btn = GAMEPAD_BUTTON_RIGHT_TRIGGER_1;  break;
        case GLFW_GAMEPAD_BUTTON_BACK:         btn = GAMEPAD_BUTTON_MIDDLE_LEFT;      break;
        case GLFW_GAMEPAD_BUTTON_GUIDE:        btn = GAMEPAD_BUTTON_MIDDLE;           break;
        case GLFW_GAMEPAD_BUTTON_START:        btn = GAMEPAD_BUTTON_MIDDLE_RIGHT;     break;
        case GLFW_GAMEPAD_BUTTON_DPAD_UP:      btn = GAMEPAD_BUTTON_LEFT_FACE_UP;     break;
        case GLFW_GAMEPAD_BUTTON_DPAD_RIGHT:   btn = GAMEPAD_BUTTON_LEFT_FACE_RIGHT;  break;
        case GLFW_GAMEPAD_BUTTON_DPAD_DOWN:    btn = GAMEPAD_BUTTON_LEFT_FACE_DOWN;   break;
        case GLFW_GAMEPAD_BUTTON_DPAD_LEFT:    btn = GAMEPAD_BUTTON_LEFT_FACE_LEFT;   break;
        case GLFW_GAMEPAD_BUTTON_LEFT_THUMB:   btn = GAMEPAD_BUTTON_LEFT_THUMB;       break;
        case GLFW_GAMEPAD_BUTTON_RIGHT_THUMB:  btn = GAMEPAD_BUTTON_RIGHT_THUMB;      break;
        default: break;
        }

        if (btn != -1) {
            if (buttons[i] == GLFW_PRESS) {
                gamepad.curr_button_state[btn] = 1;
                gamepad.last_button_pressed = btn;
            } else {
                gamepad.curr_button_state[btn] = 0;
            }
        }
    }

    /* gamepad axes */
    const float *axes = state.axes;
    for (int i = 0; axes != NULL && i < GLFW_GAMEPAD_AXIS_LAST + 1 && i < MAX_GAMEPAD_AXIS; i++)
        gamepad.axis_state[i] = axes[i];

    /* if we want to treat trigger buttons as booleans */
    gamepad.curr_button_state[GAMEPAD_BUTTON_LEFT_TRIGGER_2]  = gamepad.axis_state[GAMEPAD_AXIS_LEFT_TRIGGER] > 0.1f;
    gamepad.curr_button_state[GAMEPAD_BUTTON_RIGHT_TRIGGER_2] = gamepad.axis_state[GAMEPAD_AXIS_RIGHT_TRIGGER] > 0.1f;

    // glfwPollEvents();
}

void mouse_scroll_callback(GLFWwindow *window, double x_offset, double y_offset)
{
    (void)window;
    Vector2 offsets = {.x = x_offset, .y = y_offset};
    mouse.curr_wheel_move = offsets;
}

void mouse_button_callback(GLFWwindow *window, int button, int action, int mods)
{
    (void) window;
    (void) mods;
    mouse.curr_button_state[button] = action;
}

void mouse_cursor_pos_callback(GLFWwindow *window, double x, double y)
{
    (void) window;

    mouse.curr_pos.x = x;
    mouse.curr_pos.y = y;
}

bool is_key_pressed(int key)
{
    bool pressed = false;

    if ((key > 0) && (key < MAX_KEYBOARD_KEYS)) {
        if ((keyboard.prev_key_state[key] == 0) && (keyboard.curr_key_state[key] == 1))
            pressed = true;
    }

    return pressed;
}

void scale(float x, float y, float z)
{
    if (mat_stack_p > 0)
        mat_stack[mat_stack_p - 1] = MatrixMultiply(MatrixScale(x, y, z), mat_stack[mat_stack_p - 1]);
    else
        r_log(RVK_ERROR, "no matrix available to scale");
}

void translate(float x, float y, float z)
{
    if (mat_stack_p > 0)
        mat_stack[mat_stack_p - 1] = MatrixMultiply(MatrixTranslate(x, y, z), mat_stack[mat_stack_p - 1]);
    else
        r_log(RVK_ERROR, "no matrix available to translate");
}

void matrix_cat(Matrix m)
{
    if (mat_stack_p > 0)
        mat_stack[mat_stack_p - 1] = MatrixMultiply(m, mat_stack[mat_stack_p - 1]);
    else
        r_log(RVK_ERROR, "no matrix available to concantenate");
}

int get_fps()
{
    double frame_time = get_frame_time();
    if (frame_time == 0) return 0;
    else return (int)roundf(1.0f / frame_time);
}

int get_avg_fps()
{
    int fps = 0;

    static int index = 0;
    static double history[FPS_CAPTURE_FRAMES_COUNT] = {0};
    static double average = 0, last = 0;
    double fps_frame = get_frame_time();

    if (frame_ctx.time.frame_count == 0) {
        average = 0;
        last = 0;
        index = 0;

        for (int i = 0; i < FPS_CAPTURE_FRAMES_COUNT; i++) history[i] = 0;
    }

    if (fps_frame == 0) return 0;

    if ((get_time() - last) > FPS_STEP)
    {
        last = get_time();
        index = (index + 1) % FPS_CAPTURE_FRAMES_COUNT;
        average -= history[index];
        history[index] = fps_frame / FPS_CAPTURE_FRAMES_COUNT;
        average += history[index];
    }

    fps = (int)roundf((float)1.0f/average);

    return fps;
}

float get_avg_frame_time()
{
    static int index = 0;
    static double history[FPS_CAPTURE_FRAMES_COUNT] = {0};
    static double average = 0, last = 0;
    double fps_frame = get_frame_time();

    if (frame_ctx.time.frame_count == 0) {
        average = 0;
        last = 0;
        index = 0;

        for (int i = 0; i < FPS_CAPTURE_FRAMES_COUNT; i++) history[i] = 0;
    }

    if (fps_frame == 0) return 0;

    if ((get_time() - last) > FPS_STEP)
    {
        last = get_time();
        index = (index + 1) % FPS_CAPTURE_FRAMES_COUNT;
        average -= history[index];
        history[index] = fps_frame / FPS_CAPTURE_FRAMES_COUNT;
        average += history[index];
    }

    return average;
}

void log_fps()
{
    static int fps = -1;
    int curr_fps = get_avg_fps();
    if (curr_fps != fps) {
        printf("FPS: %d (%fms)\n", curr_fps, get_avg_frame_time() * 1000.0f);
        fps = curr_fps;
    }
}

Frame_Context get_frame_ctx()
{
    return frame_ctx;
}

VkFramebuffer get_current_frame_buffer()
{
    return vk_ctx.swapchain.framebuffers[frame_ctx.img_idx];
}

Font load_font(const char *file_path, int font_height)
{
    bool result = true;

    Font font = {
        .bitmap_width = DEFAULT_BITMAP_WIDTH,
        .bitmap_height = DEFAULT_BITMAP_HEIGHT,
        .bitmap = malloc(DEFAULT_BITMAP_WIDTH*DEFAULT_BITMAP_HEIGHT),
        .height = font_height,
    };

    String_Builder sb = {0};
    if (!read_entire_file(file_path, &sb)) return_defer(false);
    int res = stbtt_BakeFontBitmap((unsigned char *)sb.items, 0, font.height, font.bitmap,
                                   font.bitmap_width, font.bitmap_height, FIRST_CHAR, CHAR_COUNT,
                                   (stbtt_bakedchar*)font.glyphs);
    if (res <= 0) {
        printf("ERROR: unable to fully bake font bitmap (return code: %d)\n", res);
        printf("       if return is negative, returns the negative of the number of characters that fit\n");
        printf("       if return is 0, no characters fit and no rows were used\n");
        printf("       try increasing DEFAULT_BITMAP_WIDTH/HEIGHT in creese_2D.c\n");
        return_defer(false);
    }

defer:
    sb_free(sb);
    if (!result) free(font.bitmap);
    return font;
}

void unload_font(Font font)
{
    free(font.bitmap);
}

VkDescriptorSetLayout *get_descriptor_set_layout(Descriptor_Set_Name ds_name);

void draw_text_at_base(const char *text, size_t text_len, int x, int y, Color color)
{
    if (!standard.text.default_font.bitmap)
        standard.text.default_font = load_font("assets/RobotoMono-Medium.ttf", DEFAULT_FONT_SIZE);
    draw_text_at_base_ex(standard.text.default_font, text, text_len, x, y, color);
}

Rvk_Pipeline get_pipeline(Pipeline_Name pl_name);

void draw_text_at_base_ex(Font font, const char *text, size_t text_len, int x, int y, Color color)
{
    if (standard.text.ds == VK_NULL_HANDLE) {
        vk_allocate_descriptor_sets(vk_ctx.device.logical, &standard.text.ds,
                                    .descriptorPool = vk_ctx.pool,
                                    .descriptorSetCount = 1,
                                    .pSetLayouts = get_descriptor_set_layout(DS_LAYOUT_TEXT));

        VkExtent2D extent = {.width = font.bitmap_width, .height = font.bitmap_height};
        standard.text.bitmap = r_create_texture_with_data(vk_ctx.device, extent, VK_FORMAT_R8_UNORM, font.bitmap);
        assert(standard.text.ds);
        VkWriteDescriptorSet write = {
            .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
            .dstBinding = 0,
            .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
            .descriptorCount = 1,
            .dstSet = standard.text.ds,
            .pImageInfo = &standard.text.bitmap.info,
        };
        vkUpdateDescriptorSets(vk_ctx.device.logical, 1, &write, 0, NULL);

    }

    VkCommandBuffer cb = vk_ctx.device.cmd_buff;
    Rvk_Pipeline pipeline = get_pipeline(PIPELINE_TEXT);
    vkCmdBindPipeline(cb, 0, pipeline.handle);
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline.layout,
                            0, 1, &standard.text.ds, 0, NULL);
    r_cmd_set_viewport_scissor(cb, vk_ctx.swapchain.extent);

    int x_advance = 0;
    for (size_t c = 0; c < text_len; c++) {
        uint8_t ch = text[c];
        if (!(FIRST_CHAR <= ch && ch < (CHAR_COUNT + FIRST_CHAR))) continue;
        Glyph glyph = font.glyphs[ch-FIRST_CHAR];
        standard.text.push_const.color = color_to_uint32_t(color);
        standard.text.push_const.x = x + x_advance + glyph.x_offset;
        standard.text.push_const.y = y + glyph.y_offset;
        standard.text.push_const.x0 = glyph.x0;
        standard.text.push_const.y0 = glyph.y0;
        standard.text.push_const.x1 = glyph.x1;
        standard.text.push_const.y1 = glyph.y1;
        standard.text.push_const.window_width = window.width;
        standard.text.push_const.window_height= window.height;

        vkCmdPushConstants(cb, pipeline.layout, VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,
                           0, sizeof(standard.text.push_const), &standard.text.push_const);
        vkCmdDraw(cb, 6, 1, 0, 0);

        x_advance += glyph.x_advance;
    }
}

uint32_t color_to_uint32_t(Color color)
{
    uint32_t r = color.r;
    uint32_t g = color.g;
    uint32_t b = color.b;
    uint32_t a = color.a;
    return a<<24 | b<<16 | g<<8 | r;
}

Color uint32_t_to_color(uint32_t rgba)
{
    Color c = {0};
    uint32_t r = (rgba>> 0)&0xff;
    uint32_t g = (rgba>> 8)&0xff;
    uint32_t b = (rgba>>16)&0xff;
    uint32_t a = (rgba>>24)&0xff;
    c.r = r;
    c.g = g;
    c.b = b;
    c.a = a;
    return c;
}

Color color_from_hsv(float hue, float saturation, float value)
{
    Color color = { 0, 0, 0, 255 };

    // Red channel
    float k = fmodf((5.0f + hue/60.0f), 6);
    float t = 4.0f - k;
    k = (t < k)? t : k;
    k = (k < 1)? k : 1;
    k = (k > 0)? k : 0;
    color.r = (unsigned char)((value - value*saturation*k)*255.0f);

    // Green channel
    k = fmodf((3.0f + hue/60.0f), 6);
    t = 4.0f - k;
    k = (t < k)? t : k;
    k = (k < 1)? k : 1;
    k = (k > 0)? k : 0;
    color.g = (unsigned char)((value - value*saturation*k)*255.0f);

    // Blue channel
    k = fmodf((1.0f + hue/60.0f), 6);
    t = 4.0f - k;
    k = (t < k)? t : k;
    k = (k < 1)? k : 1;
    k = (k > 0)? k : 0;
    color.b = (unsigned char)((value - value*saturation*k)*255.0f);

    return color;
}

VkPipelineShaderStageCreateInfo load_compute_shader(const char *file_path, String_Builder *sb)
{
    VkPipelineShaderStageCreateInfo ci = {0};

    sb->count = 0;
    if (read_entire_file(file_path, sb))
        ci = r_create_compute_shader_stage_ci(vk_ctx.device.logical, sb->count, (uint32_t*)sb->items);

    return ci;
}

void unload_shader(VkPipelineShaderStageCreateInfo ci)
{
    vkDestroyShaderModule(vk_ctx.device.logical, ci.module, NULL);
}

void destroy_pipeline(Rvk_Pipeline pipeline)
{
    vkDestroyPipeline(vk_ctx.device.logical, pipeline.handle, NULL);
    vkDestroyPipelineLayout(vk_ctx.device.logical, pipeline.layout, NULL);
}

Rvk_Buffer create_compute_buffer(size_t size)
{
    return r_create_compute_buffer(vk_ctx.device, size);
}

Rvk_Buffer create_compute_buffer_with_data(size_t size, void *data)
{
    return r_create_compute_buffer_with_data(vk_ctx.device, size, data);
}

void destroy_buffer(Rvk_Buffer buff)
{
    r_destroy_rvk_buffer(vk_ctx.device.logical, buff);
}

void destroy_rvk_texture(Rvk_Texture texture)
{
    r_destroy_texture(vk_ctx.device.logical, texture);
}

void unload_texture(Texture_2D texture)
{
    r_destroy_texture(vk_ctx.device.logical, texture.texture);
}

Rvk_Buffer create_vertex_buffer(size_t size, void *vertices)
{
    return r_create_vertex_buffer(vk_ctx.device, size, vertices);
}

Rvk_Buffer create_index_buffer(size_t size, void *indices)
{
    return r_create_index_buffer(vk_ctx.device, size, indices);
}

Rvk_Buffer create_mapped_staging_buffer(size_t size)
{
    return r_create_mapped_staging_buffer(vk_ctx.device, size);
}

Rvk_Buffer create_mapped_uniform_buffer(size_t size)
{
    return r_create_mapped_uniform_buffer(vk_ctx.device, size);
}

Rvk_Buffer create_mapped_compute_buffer(size_t size)
{
    return r_create_mapped_compute_buffer(vk_ctx.device, size);
}

Rvk_Pipeline create_triangle_rvk_pipeline(const char *vert_shader, const char *frag_shader, VkPipelineLayout layout, VkPipelineVertexInputStateCreateInfo vert_input)
{
    Rvk_Pipeline pl = {.layout = layout};
    VkPipelineShaderStageCreateInfo stages[2];
    String_Builder sb = {0};

    /* load shaders */
    read_entire_file(vert_shader, &sb);
    stages[0] = r_create_vertex_stage_ci(vk_ctx.device.logical, sb.count, (uint32_t*)sb.items);
    assert(stages[0].module);
    sb.count = 0; // reuse memory
    read_entire_file(frag_shader, &sb);
    stages[1] = r_create_fragment_stage_ci(vk_ctx.device.logical, sb.count, (uint32_t*)sb.items);
    assert(stages[1].module);
    sb.count = 0;

    VkPipelineVertexInputStateCreateInfo *p_vert_input = NULL;
    if (vert_input.sType != VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO)
        p_vert_input = r_temp_default_empty_input_state_ci();
    else
        p_vert_input = &vert_input;

    /* temporary allocator */
    size_t temp_alloc_save_point = r_temp_save();
    vk_create_graphics_pipeline(vk_ctx.device.logical, NULL, NULL, &pl.handle,
                                .stageCount = ARRAY_LEN(stages),
                                .pStages = stages,
                                .pVertexInputState = p_vert_input,
                                .pInputAssemblyState = r_temp_default_input_assembly_state_ci(),
                                .pViewportState = r_temp_default_viewport_state_ci(vk_ctx.swapchain.extent),
                                .pRasterizationState = r_temp_default_rasterization_state_ci(),
                                .pMultisampleState = r_temp_default_multisample_state_ci(),
                                .pDepthStencilState = r_temp_default_depth_stencil_state_ci(),
                                .pColorBlendState = r_temp_default_color_blend_state_ci(),
                                .pDynamicState = r_temp_default_dynamic_state_ci(),
                                .layout = pl.layout,
                                .renderPass = vk_ctx.swapchain.render_pass);
    r_temp_rewind(temp_alloc_save_point);

    vkDestroyShaderModule(vk_ctx.device.logical, stages[0].module, NULL);
    vkDestroyShaderModule(vk_ctx.device.logical, stages[1].module, NULL);
    sb_free(sb);

    return pl;
}

Rvk_Pipeline create_ccw_triangle_rvk_pipeline(const char *vert_shader, const char *frag_shader, VkPipelineLayout layout, VkPipelineVertexInputStateCreateInfo vert_input)
{
    Rvk_Pipeline pl = {.layout = layout};
    VkPipelineShaderStageCreateInfo stages[2];
    String_Builder sb = {0};

    /* load shaders */
    read_entire_file(vert_shader, &sb);
    stages[0] = r_create_vertex_stage_ci(vk_ctx.device.logical, sb.count, (uint32_t*)sb.items);
    assert(stages[0].module);
    sb.count = 0; // reuse memory
    read_entire_file(frag_shader, &sb);
    stages[1] = r_create_fragment_stage_ci(vk_ctx.device.logical, sb.count, (uint32_t*)sb.items);
    assert(stages[1].module);
    sb.count = 0;

    VkPipelineVertexInputStateCreateInfo *p_vert_input = NULL;
    if (vert_input.sType != VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO)
        p_vert_input = r_temp_default_empty_input_state_ci();
    else
        p_vert_input = &vert_input;

    /* temporary allocator */
    size_t temp_alloc_save_point = r_temp_save();
    vk_create_graphics_pipeline(vk_ctx.device.logical, NULL, NULL, &pl.handle,
                                .stageCount = ARRAY_LEN(stages),
                                .pStages = stages,
                                .pVertexInputState = p_vert_input,
                                .pInputAssemblyState = r_temp_default_input_assembly_state_ci(),
                                .pViewportState = r_temp_default_viewport_state_ci(vk_ctx.swapchain.extent),
                                .pRasterizationState = r_temp_ccw_rasterization_state_ci(),
                                .pMultisampleState = r_temp_default_multisample_state_ci(),
                                .pDepthStencilState = r_temp_default_depth_stencil_state_ci(),
                                .pColorBlendState = r_temp_default_color_blend_state_ci(),
                                .pDynamicState = r_temp_default_dynamic_state_ci(),
                                .layout = pl.layout,
                                .renderPass = vk_ctx.swapchain.render_pass);
    r_temp_rewind(temp_alloc_save_point);

    vkDestroyShaderModule(vk_ctx.device.logical, stages[0].module, NULL);
    vkDestroyShaderModule(vk_ctx.device.logical, stages[1].module, NULL);
    sb_free(sb);

    return pl;
}

Rvk_Pipeline create_triangle_blend_rvk_pipeline(const char *vert_shader, const char *frag_shader, VkPipelineLayout layout, VkPipelineVertexInputStateCreateInfo vert_input)
{
    Rvk_Pipeline pl = {.layout = layout};
    VkPipelineShaderStageCreateInfo stages[2];
    String_Builder sb = {0};

    /* load shaders */
    read_entire_file(vert_shader, &sb);
    stages[0] = r_create_vertex_stage_ci(vk_ctx.device.logical, sb.count, (uint32_t*)sb.items);
    assert(stages[0].module);
    sb.count = 0; // reuse memory
    read_entire_file(frag_shader, &sb);
    stages[1] = r_create_fragment_stage_ci(vk_ctx.device.logical, sb.count, (uint32_t*)sb.items);
    assert(stages[1].module);
    sb.count = 0;

    /* color blend */
    VkPipelineColorBlendAttachmentState color_blend = {
        .colorWriteMask = 0xf, // rgba
        .blendEnable = VK_TRUE,
        .colorBlendOp = VK_BLEND_OP_ADD,
        .srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA,
        .dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
        .alphaBlendOp = VK_BLEND_OP_ADD,
        .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
        .dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO,
    };
    VkPipelineColorBlendStateCreateInfo color_blend_ci = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .attachmentCount = 1,
        .pAttachments = &color_blend,
        .logicOp = VK_LOGIC_OP_COPY,
    };


    /* temporary allocator */
    size_t temp_alloc_save_point = r_temp_save();
    vk_create_graphics_pipeline(vk_ctx.device.logical, NULL, NULL, &pl.handle,
                                .stageCount = ARRAY_LEN(stages),
                                .pStages = stages,
                                .pVertexInputState = &vert_input,
                                .pInputAssemblyState = r_temp_default_input_assembly_state_ci(),
                                .pViewportState = r_temp_default_viewport_state_ci(vk_ctx.swapchain.extent),
                                .pRasterizationState = r_temp_default_rasterization_state_ci(),
                                .pMultisampleState = r_temp_default_multisample_state_ci(),
                                .pDepthStencilState = r_temp_default_depth_stencil_state_ci(),
                                .pColorBlendState = &color_blend_ci,
                                .pDynamicState = r_temp_default_dynamic_state_ci(),
                                .layout = pl.layout,
                                .renderPass = vk_ctx.swapchain.render_pass);
    r_temp_rewind(temp_alloc_save_point);

    vkDestroyShaderModule(vk_ctx.device.logical, stages[0].module, NULL);
    vkDestroyShaderModule(vk_ctx.device.logical, stages[1].module, NULL);
    sb_free(sb);

    return pl;
}

void begin_render_pass(Color color)
{
    float r = color.r/255.0f;
    float g = color.g/255.0f;
    float b = color.b/255.0f;
    float a = color.a/255.0f;

    VkClearValue clear_color = {
        .color = {
            {r, g, b, a}
        }
    };
    VkClearValue clear_depth = {
        .depthStencil = {
            .depth = 1.0f,
            .stencil = 0,
        }
    };
    VkClearValue clear_values[] = {clear_color, clear_depth};
    VkExtent2D extent = {window.width, window.height};
    VkFramebuffer fb = get_current_frame_buffer();
    VkRenderPassBeginInfo begin_rp = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
        .renderPass  = vk_ctx.swapchain.render_pass,
        .framebuffer = fb,
        .renderArea.extent = extent,
        .clearValueCount = ARRAY_LEN(clear_values),
        .pClearValues = clear_values,
    };
    vkCmdBeginRenderPass(vk_ctx.device.cmd_buff, &begin_rp, VK_SUBPASS_CONTENTS_INLINE);
}

void end_render_pass()
{
    vkCmdEndRenderPass(vk_ctx.device.cmd_buff);
}

void bind_graphics_pipeline(VkPipeline pl)
{
    vkCmdBindPipeline(vk_ctx.device.cmd_buff, VK_PIPELINE_BIND_POINT_GRAPHICS, pl);
}

void rotate_x(float angle)
{
    if (mat_stack_p > 0)
        mat_stack[mat_stack_p - 1] = MatrixMultiply(MatrixRotateX(angle), mat_stack[mat_stack_p - 1]);
    else
        r_log(RVK_ERROR, "no matrix available to rotate x");
}

void rotate_y(float angle)
{
    if (mat_stack_p > 0)
        mat_stack[mat_stack_p - 1] = MatrixMultiply(MatrixRotateY(angle), mat_stack[mat_stack_p - 1]);
    else
        r_log(RVK_ERROR, "no matrix available to rotate y");
}

void rotate_z(float angle)
{
    if (mat_stack_p > 0)
        mat_stack[mat_stack_p - 1] = MatrixMultiply(MatrixRotateZ(angle), mat_stack[mat_stack_p - 1]);
    else
        r_log(RVK_ERROR, "no matrix available to rotate z");
}

void init_draw_model_uniform()
{
    standard.draw_model.uniform.buffer = r_create_mapped_uniform_buffer(vk_ctx.device, sizeof(standard.draw_model.uniform.data));
    set_standard_light_pos((Vector3){2.0f, 2.0f, 5.0f});
}

bool rvk_buffers_equal(Rvk_Buffer a, Rvk_Buffer b)
{
    return a.info.buffer == b.info.buffer;
}

void unload_model(Model model)
{
    //TODO("properly unload key frames");
    for (size_t i = 0; i < model.meshes.count; i++) {
        Mesh mesh = model.meshes.items[i];
        da_free(mesh.cpu.positions);
        da_free(mesh.cpu.normals);
        da_free(mesh.cpu.uvs);
        da_free(mesh.cpu.tangets);
        da_free(mesh.cpu.colors);
        da_free(mesh.cpu.indices);
        da_free(mesh.cpu.anim_positions);
        da_free(mesh.cpu.anim_normals);

        destroy_buffer(mesh.gpu.vertex);
        destroy_buffer(mesh.gpu.index);

        /* only destroy the phony buffer once */
        Rvk_Buffer phony = model.phony.buffer;
        if (!rvk_buffers_equal(mesh.gpu.normal,         phony)) destroy_buffer(mesh.gpu.normal);
        if (!rvk_buffers_equal(mesh.gpu.uv,             phony)) destroy_buffer(mesh.gpu.uv);
        if (!rvk_buffers_equal(mesh.gpu.tanget,         phony)) destroy_buffer(mesh.gpu.tanget);
        if (!rvk_buffers_equal(mesh.gpu.color,          phony)) destroy_buffer(mesh.gpu.color);
        if (!rvk_buffers_equal(mesh.gpu.bone_index,     phony)) destroy_buffer(mesh.gpu.bone_index);
        if (!rvk_buffers_equal(mesh.gpu.weight,         phony)) destroy_buffer(mesh.gpu.weight);
        if (!rvk_buffers_equal(mesh.gpu.staging_vertex, phony)) destroy_buffer(mesh.gpu.staging_vertex);
        if (!rvk_buffers_equal(mesh.gpu.staging_normal, phony)) destroy_buffer(mesh.gpu.staging_normal);
    }

    for (size_t i = 0; i < model.textures.count; i++) {
        free(model.images.items[i].data);
        destroy_rvk_texture(model.textures.items[i]);
    }

    destroy_rvk_texture(model.phony.texture);
    destroy_buffer(model.phony.buffer);
}

void load_model_gpu(Model *model)
{
    /* create phony attribute buffer and phony texture */
    model->phony.buffer  = create_compute_buffer_with_data(sizeof(model->phony.data), &model->phony.data);
    model->phony.image   = (Image){.width = 1, .height = 1, .data = &model->phony.data, };
    model->phony.texture = load_rvk_texture_from_image(model->phony.image);

    /* initialize uniform buffer if it's not already */
    if (!standard.draw_model.uniform.buffer.info.buffer) init_draw_model_uniform();

    /* create textures */
    for (size_t i = 0; i < model->images.count; i++) {
        Rvk_Texture texture = load_rvk_texture_from_image(model->images.items[i]);
        da_append(&model->textures, texture);
    }

    /* create compute buffers for the attributes, and also textures */
    for (size_t i = 0; i < model->meshes.count; i++) {
        Mesh *mesh = &model->meshes.items[i];

        /* vertex and index buffers are required, everything else is optional */
        size_t size = mesh->cpu.positions.count*sizeof(*mesh->cpu.positions.items);
        assert(size);
        mesh->gpu.vertex = create_vertex_buffer(size, mesh->cpu.positions.items);
        size = mesh->cpu.indices.count*sizeof(*mesh->cpu.indices.items);
        assert(size);
        mesh->gpu.index = create_index_buffer(size, mesh->cpu.indices.items);

        size = mesh->cpu.normals.count*sizeof(*mesh->cpu.normals.items);
        if (size) {
            assert(mesh->gpu.normal.info.buffer == NULL);
            mesh->gpu.normal = create_compute_buffer_with_data(size, mesh->cpu.normals.items);
            mesh->gpu.mask |= 1<<ATTRIBUTE_NORMAL;
        } else mesh->gpu.normal = model->phony.buffer;

        size = mesh->cpu.uvs.count*sizeof(*mesh->cpu.uvs.items);
        if (size) {
            assert(mesh->gpu.uv.info.buffer == NULL);
            mesh->gpu.uv = create_compute_buffer_with_data(size, mesh->cpu.uvs.items);
            mesh->gpu.mask |= 1<<ATTRIBUTE_UV;
        } else mesh->gpu.uv = model->phony.buffer;

        size = mesh->cpu.colors.count*sizeof(*mesh->cpu.colors.items);
        if (size) {
            assert(mesh->gpu.color.info.buffer == NULL);
            mesh->gpu.color = create_compute_buffer_with_data(size, mesh->cpu.colors.items);
            mesh->gpu.mask |= 1<<ATTRIBUTE_COLOR;
        } else mesh->gpu.color = model->phony.buffer;

        size = mesh->cpu.tangets.count*sizeof(*mesh->cpu.tangets.items);
        if (size) {
            assert(mesh->gpu.tanget.info.buffer == NULL);
            mesh->gpu.tanget = create_compute_buffer_with_data(size, mesh->cpu.tangets.items);
            mesh->gpu.mask |= 1<<ATTRIBUTE_TANGET;
        } else mesh->gpu.tanget = model->phony.buffer;

        size = mesh->cpu.bone_indices.count*sizeof(*mesh->cpu.bone_indices.items);
        if (size) {
            assert(mesh->gpu.bone_index.info.buffer == NULL);
            mesh->gpu.bone_index = create_compute_buffer_with_data(size, mesh->cpu.bone_indices.items);
            mesh->gpu.mask |= 1<<ATTRIBUTE_BONE_INDEX;
        } else mesh->gpu.bone_index = model->phony.buffer;

        size = mesh->cpu.weights.count*sizeof(*mesh->cpu.weights.items);
        if (size) {
            assert(mesh->gpu.weight.info.buffer == NULL);
            mesh->gpu.weight = create_compute_buffer_with_data(size, mesh->cpu.weights.items);
            mesh->gpu.mask |= 1<<ATTRIBUTE_WEIGHT;
        } else mesh->gpu.weight = model->phony.buffer;

        /* allocate animation positions and normals if we have joints */
        if (mesh->gpu.mask & 1<<ATTRIBUTE_BONE_INDEX) {
            bool has_normals = mesh->gpu.mask & 1<<ATTRIBUTE_NORMAL;
            Vector3 v = {0};
            for (size_t m = 0; m < mesh->cpu.positions.count; m++) {
                da_append(&mesh->cpu.anim_positions, v);
                if (has_normals) da_append(&mesh->cpu.anim_normals, v);
            }

            size = mesh->cpu.positions.count*sizeof(*mesh->cpu.positions.items);
            mesh->gpu.staging_vertex = create_mapped_staging_buffer(size);

            size = mesh->cpu.normals.count*sizeof(*mesh->cpu.normals.items);
            if (has_normals) mesh->gpu.staging_normal = create_mapped_staging_buffer(size);
            else             mesh->gpu.staging_normal = model->phony.buffer;
        } else {
            mesh->gpu.staging_vertex = model->phony.buffer;
            mesh->gpu.staging_normal = model->phony.buffer;
        }

        /* get the image info */
        VkDescriptorImageInfo *albedo_image_info = NULL;
        VkDescriptorImageInfo *normal_image_info = NULL;
        VkDescriptorImageInfo *metallic_roughness_image_info = NULL;
        if (mesh->material.mask & 1<<MATERIAL_ALBEDO)
            albedo_image_info = &model->textures.items[mesh->material.albedo_image_index].info;
        else
            albedo_image_info = &model->phony.texture.info;
        if (mesh->material.mask & 1<<MATERIAL_NORMAL)
            normal_image_info = &model->textures.items[mesh->material.normal_image_index].info;
        else
            normal_image_info = &model->phony.texture.info;
        if (mesh->material.mask & 1<<MATERIAL_METALLIC_ROUGHNESS)
            metallic_roughness_image_info = &model->textures.items[mesh->material.metallic_roughness_image_index].info;
        else
            metallic_roughness_image_info = &model->phony.texture.info;

        vk_allocate_descriptor_sets(vk_ctx.device.logical, &mesh->gpu.ds,
                                    .descriptorPool = vk_ctx.pool,
                                    .descriptorSetCount = 1,
                                    .pSetLayouts = get_descriptor_set_layout(DS_LAYOUT_DRAW_MODEL));

        /* update descriptor set */
        VkWriteDescriptorSet writes[] = {
            {
                .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .dstBinding = 0,
                .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                .descriptorCount = 1,
                .dstSet = mesh->gpu.ds,
                .pBufferInfo = &standard.draw_model.uniform.buffer.info,
            },
            {
                .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .dstBinding = 1,
                .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                .descriptorCount = 1,
                .dstSet = mesh->gpu.ds,
                .pBufferInfo = &mesh->gpu.normal.info,
            },
            {
                .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .dstBinding = 2,
                .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                .descriptorCount = 1,
                .dstSet = mesh->gpu.ds,
                .pBufferInfo = &mesh->gpu.uv.info,
            },
            {
                .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .dstBinding = 3,
                .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                .descriptorCount = 1,
                .dstSet = mesh->gpu.ds,
                .pBufferInfo = &mesh->gpu.color.info,
            },
            {
                .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .dstBinding = 4,
                .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                .descriptorCount = 1,
                .dstSet = mesh->gpu.ds,
                .pBufferInfo = &mesh->gpu.tanget.info,
            },
            {
                .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .dstBinding = 5,
                .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                .descriptorCount = 1,
                .dstSet = mesh->gpu.ds,
                .pBufferInfo = &mesh->gpu.bone_index.info,
            },
            {
                .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .dstBinding = 6,
                .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                .descriptorCount = 1,
                .dstSet = mesh->gpu.ds,
                .pBufferInfo = &mesh->gpu.weight.info,
            },
            {
                .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .dstBinding = 7,
                .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                .descriptorCount = 1,
                .dstSet = mesh->gpu.ds,
                .pImageInfo = albedo_image_info,
            },
            {
                .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .dstBinding = 8,
                .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                .descriptorCount = 1,
                .dstSet = mesh->gpu.ds,
                .pImageInfo = normal_image_info,
            },
            {
                .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .dstBinding = 9,
                .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                .descriptorCount = 1,
                .dstSet = mesh->gpu.ds,
                .pImageInfo = metallic_roughness_image_info,
            },
        };
        vkUpdateDescriptorSets(vk_ctx.device.logical, ARRAY_LEN(writes), writes, 0, NULL);
    }
}

void draw_model(Model model)
{
    VkCommandBuffer cb = get_command_buffer();
    Rvk_Pipeline pipeline = get_pipeline(PIPELINE_DRAW_MODEL_CCW);
    bind_graphics_pipeline(pipeline.handle);
    set_viewport_scissor();

    /* TODO: at some point we may want to get the model matrix from scene data */
    standard.draw_model.push_const.model = MatrixToFloatV(get_model());

    for (size_t i = 0; i < model.meshes.count; i++) {
        Mesh mesh = model.meshes.items[i];
        standard.draw_model.push_const.attribute_mask = mesh.gpu.mask;
        standard.draw_model.push_const.material_mask = mesh.material.mask;
        uint32_t color = color_to_uint32_t(mesh.material.color);
        uint32_t default_color = color_to_uint32_t(MAGENTA);
        standard.draw_model.push_const.color = color ? color : default_color;
        VkShaderStageFlags flags = VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT;
        size_t size = sizeof(standard.draw_model.push_const);
        vkCmdPushConstants(cb, pipeline.layout, flags, 0, size, &standard.draw_model.push_const);
        vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                pipeline.layout, 0, 1,
                                &mesh.gpu.ds, 0, NULL);
        VkDeviceSize offsets[] = {0};
        vkCmdBindVertexBuffers(cb, 0, 1, &mesh.gpu.vertex.info.buffer, offsets);
        vkCmdBindIndexBuffer(cb, mesh.gpu.index.info.buffer, 0, VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexed(cb, mesh.cpu.indices.count, 1, 0, 0, 0);
    }
}

void draw_mesh(Mesh mesh)
{
    VkCommandBuffer cb = get_command_buffer();
    Rvk_Pipeline pipeline = get_pipeline(PIPELINE_DRAW_MODEL_CCW);
    bind_graphics_pipeline(pipeline.handle);
    set_viewport_scissor();

    /* at some point we may want to get the model matrix from scene data */
    standard.draw_model.push_const.model = MatrixToFloatV(get_model());

    standard.draw_model.push_const.attribute_mask = mesh.gpu.mask;
    standard.draw_model.push_const.material_mask = mesh.material.mask;
    uint32_t color = color_to_uint32_t(mesh.material.color);
    uint32_t default_color = color_to_uint32_t(MAGENTA);
    standard.draw_model.push_const.color = color ? color : default_color;
    VkShaderStageFlags flags = VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT;
    size_t size = sizeof(standard.draw_model.push_const);
    vkCmdPushConstants(cb, pipeline.layout, flags, 0, size, &standard.draw_model.push_const);
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS,
                            pipeline.layout, 0, 1,
                            &mesh.gpu.ds, 0, NULL);
    VkDeviceSize offsets[] = {0};
    vkCmdBindVertexBuffers(cb, 0, 1, &mesh.gpu.vertex.info.buffer, offsets);
    vkCmdBindIndexBuffer(cb, mesh.gpu.index.info.buffer, 0, VK_INDEX_TYPE_UINT32);
    vkCmdDrawIndexed(cb, mesh.cpu.indices.count, 1, 0, 0, 0);
}

void draw_mesh_no_culling(Mesh mesh)
{
    VkCommandBuffer cb = get_command_buffer();
    Rvk_Pipeline pipeline = get_pipeline(PIPELINE_DRAW_MODEL_NO_CULLING);
    bind_graphics_pipeline(pipeline.handle);
    set_viewport_scissor();

    /* at some point we may want to get the model matrix from scene data */
    standard.draw_model.push_const.model = MatrixToFloatV(get_model());

    standard.draw_model.push_const.attribute_mask = mesh.gpu.mask;
    standard.draw_model.push_const.material_mask = mesh.material.mask;
    uint32_t color = color_to_uint32_t(mesh.material.color);
    uint32_t default_color = color_to_uint32_t(MAGENTA);
    standard.draw_model.push_const.color = color ? color : default_color;
    VkShaderStageFlags flags = VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT;
    size_t size = sizeof(standard.draw_model.push_const);
    vkCmdPushConstants(cb, pipeline.layout, flags, 0, size, &standard.draw_model.push_const);
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS,
                            pipeline.layout, 0, 1,
                            &mesh.gpu.ds, 0, NULL);
    VkDeviceSize offsets[] = {0};
    vkCmdBindVertexBuffers(cb, 0, 1, &mesh.gpu.vertex.info.buffer, offsets);
    vkCmdBindIndexBuffer(cb, mesh.gpu.index.info.buffer, 0, VK_INDEX_TYPE_UINT32);
    vkCmdDrawIndexed(cb, mesh.cpu.indices.count, 1, 0, 0, 0);
}

Image load_image(const char *file_name)
{
    Image img = {0};
    int channels;
    img.data = stbi_load(file_name, &img.width, &img.height, &channels, STBI_rgb_alpha);
    if (!img.data) printf("ERROR: failed to load image %s\n", file_name);
    return img;
}

void disable_render_pass()
{
    standard.options.disable_render_pass = true;
}

Rvk_Texture load_rvk_texture_from_image(Image image)
{
    VkFormat format = 0;
    VkExtent2D extent = {image.width, image.height};

    switch (image.type) {
    case IMAGE_TYPE_UNORM: format = VK_FORMAT_R8G8B8A8_UNORM; break;
    case IMAGE_TYPE_SRGB:  format = VK_FORMAT_R8G8B8A8_SRGB;  break;
    default:               format = VK_FORMAT_R8G8B8A8_SRGB;  break;
    }

    return r_create_texture_with_data(vk_ctx.device, extent, format, image.data);
}

Rvk_Texture load_rvk_texture(int width, int height, VkFormat format)
{
    assert(width > 0 && height > 0);
    VkExtent2D extent = {width, height};
    return r_create_texture(vk_ctx.device, extent, format);
}

Rvk_Texture load_rvk_texture_with_data(int width, int height, VkFormat format, void *data)
{
    assert(width > 0 && height > 0);
    VkExtent2D extent = {width, height};
    return r_create_texture_with_data(vk_ctx.device, extent, format, data);
}

VkDescriptorSetLayout *create_draw_model_ds_layout()
{
    VkDescriptorSetLayout *ds_layout = &standard.ds_layouts[DS_LAYOUT_DRAW_MODEL];

    if (*ds_layout != VK_NULL_HANDLE) printf("WARNING:create_draw_model_ds_layout: memory leak impending\n");

    VkDescriptorSetLayoutBinding bindings[] = {
        {
            .binding         = 0,
            .descriptorCount = 1,
            .descriptorType  = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
            .stageFlags      = VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,
        },
        {
            .binding         = 1,
            .descriptorCount = 1,
            .descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
            .stageFlags      = VK_SHADER_STAGE_VERTEX_BIT,
        },
        {
            .binding         = 2,
            .descriptorCount = 1,
            .descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
            .stageFlags      = VK_SHADER_STAGE_VERTEX_BIT,
        },
        {
            .binding         = 3,
            .descriptorCount = 1,
            .descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
            .stageFlags      = VK_SHADER_STAGE_VERTEX_BIT,
        },
        {
            .binding         = 4,
            .descriptorCount = 1,
            .descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
            .stageFlags      = VK_SHADER_STAGE_VERTEX_BIT,
        },
        {
            .binding         = 5,
            .descriptorCount = 1,
            .descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
            .stageFlags      = VK_SHADER_STAGE_VERTEX_BIT,
        },
        {
            .binding         = 6,
            .descriptorCount = 1,
            .descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
            .stageFlags      = VK_SHADER_STAGE_VERTEX_BIT,
        },
        {
            .binding         = 7,
            .descriptorCount = 1,
            .descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
            .stageFlags      = VK_SHADER_STAGE_FRAGMENT_BIT,
        },
        {
            .binding         = 8,
            .descriptorCount = 1,
            .descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
            .stageFlags      = VK_SHADER_STAGE_FRAGMENT_BIT,
        },
        {
            .binding         = 9,
            .descriptorCount = 1,
            .descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
            .stageFlags      = VK_SHADER_STAGE_FRAGMENT_BIT,
        },
    };
    vk_create_descriptor_set_layout(vk_ctx.device.logical, NULL, ds_layout,
                                    .pBindings = bindings,
                                    .bindingCount = ARRAY_LEN(bindings));

    return ds_layout;
}


VkDescriptorSetLayout *create_text_ds_layout()
{
    VkDescriptorSetLayout *ds_layout = &standard.ds_layouts[DS_LAYOUT_TEXT];

    if (*ds_layout != VK_NULL_HANDLE) printf("WARNING:create_text_ds_layout: memory leak impending\n");

    VkDescriptorSetLayoutBinding bindings[] = {
        {
            .binding         = 0,
            .descriptorCount = 1,
            .descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
            .stageFlags      = VK_SHADER_STAGE_FRAGMENT_BIT,
        }
    };
    vk_create_descriptor_set_layout(vk_ctx.device.logical, NULL, ds_layout,
                                    .pBindings = bindings,
                                    .bindingCount = ARRAY_LEN(bindings));
    return ds_layout;
}

VkDescriptorSetLayout *create_2D_texture_ds_layout()
{
    VkDescriptorSetLayout *ds_layout = &standard.ds_layouts[DS_LAYOUT_PRIMITIVE_2D_TEXTURE];

    if (*ds_layout != VK_NULL_HANDLE) printf("WARNING:create_2D_texture_ds_layout: memory leak impending\n");

    VkDescriptorSetLayoutBinding bindings[] = {
        {
            .binding = 0,
            .descriptorCount = 1,
            .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
            .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT
        },
    };
    vk_create_descriptor_set_layout(vk_ctx.device.logical, NULL, ds_layout,
                                    .pBindings = bindings,
                                    .bindingCount = ARRAY_LEN(bindings));
    return ds_layout;

}

VkDescriptorSetLayout *get_descriptor_set_layout(Descriptor_Set_Name ds_name)
{
    VkDescriptorSetLayout *ds_layout = VK_NULL_HANDLE;

    if (!(0 <= ds_name && ds_name < DS_LAYOUT_COUNT)) {
        printf("ERROR: unrecognized ds layout type %d\n", ds_name);
        return ds_layout;
    } else {
        ds_layout = &standard.ds_layouts[ds_name];
    }

    if (*ds_layout != VK_NULL_HANDLE) return ds_layout;

    switch (ds_name) {
    case DS_LAYOUT_DRAW_MODEL:           ds_layout = create_draw_model_ds_layout(); break;
    case DS_LAYOUT_TEXT:                 ds_layout = create_text_ds_layout();       break;
    case DS_LAYOUT_PRIMITIVE_2D_TEXTURE: ds_layout = create_2D_texture_ds_layout(); break;
    default: UNREACHABLE("unreachable ds layout");
    }

    return ds_layout;
}

Rvk_Pipeline create_draw_model_pipeline(bool ccw)
{
    Rvk_Pipeline pipeline = standard.pipelines[(ccw) ? PIPELINE_DRAW_MODEL_CCW : PIPELINE_DRAW_MODEL_NO_CULLING];
    if (pipeline.handle != VK_NULL_HANDLE) printf("WARNING: memory leak create_draw_model_pipeline\n");

    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPushConstantRange pc_range = {
        .stageFlags = VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,
        .size = sizeof(standard.draw_model.push_const)
    };
    vk_create_pipeline_layout(vk_ctx.device.logical, NULL, &layout,
                              .pushConstantRangeCount = 1,
                              .pPushConstantRanges = &pc_range,
                              .setLayoutCount = 1,
                              .pSetLayouts = get_descriptor_set_layout(DS_LAYOUT_DRAW_MODEL));

    VkVertexInputAttributeDescription vert_attrs[] = {
        {
            .location = 0,
            .format   = VK_FORMAT_R32G32B32_SFLOAT,
            .offset   =  0,
        },
    };
    VkVertexInputBindingDescription vert_bindings = {
        .inputRate = VK_VERTEX_INPUT_RATE_VERTEX,
        .stride    = sizeof(Vector3),
    };
    VkPipelineVertexInputStateCreateInfo vertex_input_ci = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
        .vertexBindingDescriptionCount = 1,
        .pVertexBindingDescriptions = &vert_bindings,
        .vertexAttributeDescriptionCount = ARRAY_LEN(vert_attrs),
        .pVertexAttributeDescriptions = vert_attrs,
    };

    if (ccw) {
        pipeline = create_ccw_triangle_rvk_pipeline("shaders/draw_model.vert.glsl.spv",
                                                    "shaders/draw_model.frag.glsl.spv",
                                                    layout,
                                                    vertex_input_ci);
        standard.pipelines[PIPELINE_DRAW_MODEL_CCW] = pipeline;
    } else {
        pipeline = create_triangle_rvk_pipeline("shaders/draw_model.vert.glsl.spv",
                                                "shaders/draw_model.frag.glsl.spv",
                                                layout,
                                                vertex_input_ci);
        standard.pipelines[PIPELINE_DRAW_MODEL_NO_CULLING] = pipeline;
    }
    return pipeline;
}

Rvk_Pipeline create_text_pipeline()
{
    Rvk_Pipeline pipeline = standard.pipelines[PIPELINE_TEXT];
    if (pipeline.handle != VK_NULL_HANDLE)
        printf("WARNING: memory leak inside of create_text_pipeline\n");

    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPushConstantRange pc_range = {
        .stageFlags = VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,
        .size = sizeof(standard.text.push_const)
    };
    vk_create_pipeline_layout(vk_ctx.device.logical, NULL, &layout,
                              .pushConstantRangeCount = 1,
                              .pPushConstantRanges = &pc_range,
                              .setLayoutCount = 1,
                              .pSetLayouts = get_descriptor_set_layout(DS_LAYOUT_TEXT));
    VkPipelineVertexInputStateCreateInfo empty_vertex_input_ci = {0};
    pipeline = create_triangle_blend_rvk_pipeline("shaders/text.vert.glsl.spv",
                                                  "shaders/text.frag.glsl.spv",
                                                  layout,
                                                  empty_vertex_input_ci);
    standard.pipelines[PIPELINE_TEXT] = pipeline;
    return pipeline;
}


Rvk_Pipeline create_primitive_2D_pipeline()
{
    Rvk_Pipeline pipeline = standard.pipelines[PIPELINE_PRIMITIVE_2D];
    if (pipeline.handle != VK_NULL_HANDLE) printf("WARNING: memory leak create_primitive_2D_pipeline\n");

    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPushConstantRange pc_range = {
        .stageFlags = VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,
        .size = sizeof(standard.primitive_2D.push_const)
    };
    vk_create_pipeline_layout(vk_ctx.device.logical, NULL, &layout,
                              .pushConstantRangeCount = 1,
                              .pPushConstantRanges = &pc_range);

    VkPipelineVertexInputStateCreateInfo empty_vertex_input_ci = {0};
    pipeline = create_triangle_rvk_pipeline("shaders/primitive_2D.vert.glsl.spv",
                                            "shaders/primitive_2D.frag.glsl.spv",
                                            layout,
                                            empty_vertex_input_ci);
    standard.pipelines[PIPELINE_PRIMITIVE_2D] = pipeline;
    return pipeline;
}


Rvk_Pipeline create_primitive_2D_texture_pipeline()
{
    Rvk_Pipeline pipeline = standard.pipelines[PIPELINE_PRIMITIVE_2D_TEXTURE];
    if (pipeline.handle != VK_NULL_HANDLE) printf("WARNING: memory leak create_primitive_2D_texture_pipelien\n");

    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPushConstantRange pc_range = {
        .stageFlags = VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,
        .size = sizeof(standard.primitive_2D_texture.push_const)
    };
    vk_create_pipeline_layout(vk_ctx.device.logical, NULL, &layout,
                              .pushConstantRangeCount = 1,
                              .pPushConstantRanges = &pc_range,
                              .setLayoutCount = 1,
                              .pSetLayouts = get_descriptor_set_layout(DS_LAYOUT_PRIMITIVE_2D_TEXTURE));

    VkPipelineVertexInputStateCreateInfo empty_vertex_input_ci = {0};
    pipeline = create_triangle_rvk_pipeline("shaders/primitive_2D_texture.vert.glsl.spv",
                                            "shaders/primitive_2D_texture.frag.glsl.spv",
                                            layout,
                                            empty_vertex_input_ci);
    standard.pipelines[PIPELINE_PRIMITIVE_2D_TEXTURE] = pipeline;
    return pipeline;
}

Rvk_Pipeline get_pipeline(Pipeline_Name pl_name)
{
    Rvk_Pipeline pipeline = {0};

    if (!(0 <= pl_name && pl_name < PIPELINE_COUNT)) {
        printf("ERROR: unrecognized pipeline type %d\n", pl_name);
        return pipeline;
    } else {
        pipeline = standard.pipelines[pl_name];
    }

    if (pipeline.handle != VK_NULL_HANDLE) return pipeline;

    switch (pl_name) {
    case PIPELINE_DRAW_MODEL_CCW:        pipeline = create_draw_model_pipeline(true);       break;
    case PIPELINE_DRAW_MODEL_NO_CULLING: pipeline = create_draw_model_pipeline(false);      break;
    case PIPELINE_TEXT:                  pipeline = create_text_pipeline();                 break;
    case PIPELINE_PRIMITIVE_2D:          pipeline = create_primitive_2D_pipeline();         break;
    case PIPELINE_PRIMITIVE_2D_TEXTURE:  pipeline = create_primitive_2D_texture_pipeline(); break;
    default: UNREACHABLE("unreachable get_pipeline()");
    }

    return pipeline;
}

VkDescriptorSet create_primitive_2D_texture_ds(Rvk_Texture texture)
{
    VkDescriptorSet ds = VK_NULL_HANDLE;

    vk_allocate_descriptor_sets(vk_ctx.device.logical, &ds,
                                .descriptorPool = vk_ctx.pool,
                                .descriptorSetCount = 1,
                                .pSetLayouts = get_descriptor_set_layout(DS_LAYOUT_PRIMITIVE_2D_TEXTURE));
    assert(ds != VK_NULL_HANDLE);
    VkWriteDescriptorSet writes[] = {
        {
            .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
            .dstBinding = 0,
            .descriptorCount = 1,
            .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
            .dstSet = ds,
            .pImageInfo = &texture.info,
        },
    };
    vkUpdateDescriptorSets(vk_ctx.device.logical, ARRAY_LEN(writes), writes, 0, NULL);

    return ds;
}

Texture_2D load_texture(const char *file_name)
{
    Texture_2D t = {0};

    Image image = load_image(file_name);

    if (image.data) {
        t.width = image.width;
        t.height = image.height;
        t.texture = load_rvk_texture_from_image(image);
        free(image.data);
        t.ds = create_primitive_2D_texture_ds(t.texture);
    }

    return t;
}

void init_standard_3D_shapes()
{
    /* cube */
    Mesh mesh = {0};
    for (size_t i = 0; i < ARRAY_LEN(cube_verts); i++) {
        da_append(&mesh.cpu.positions, cube_verts[i].position);
        da_append(&mesh.cpu.colors, color_to_uint32_t(cube_verts[i].color));
        da_append(&mesh.cpu.normals, cube_verts[i].normal);
        da_append(&mesh.cpu.indices, i);
    }
    da_append(&standard.shapes_3D.meshes, mesh);

    /* tetrahedron */
    mesh = (Mesh){0};
    for (size_t i = 0; i < ARRAY_LEN(tetrahedron_verts); i++) {
        da_append(&mesh.cpu.positions, tetrahedron_verts[i].position);
        da_append(&mesh.cpu.colors, color_to_uint32_t(tetrahedron_verts[i].color));
    }
    for (size_t i = 0; i < ARRAY_LEN(tetrahedron_indices); i++)
        da_append(&mesh.cpu.indices, tetrahedron_indices[i]);
    da_append(&standard.shapes_3D.meshes, mesh);

    /* quad */
    mesh = (Mesh){0};
    for (size_t i = 0; i < ARRAY_LEN(quad_verts); i++) {
        da_append(&mesh.cpu.positions, quad_verts[i].position);
        da_append(&mesh.cpu.colors, color_to_uint32_t(quad_verts[i].color));
    }
    for (size_t i = 0; i < ARRAY_LEN(quad_indices); i++)
        da_append(&mesh.cpu.indices, quad_indices[i]);
    da_append(&standard.shapes_3D.meshes, mesh);

    /* triangle */
    mesh = (Mesh){0};
    for (size_t i = 0; i < ARRAY_LEN(triangle_verts); i++) {
        da_append(&mesh.cpu.positions, triangle_verts[i].position);
        da_append(&mesh.cpu.colors, color_to_uint32_t(triangle_verts[i].color));
        da_append(&mesh.cpu.indices, i);
    }
    da_append(&standard.shapes_3D.meshes, mesh);

    load_model_gpu(&standard.shapes_3D);
}

void draw_shape_3D(Shape_3D shape)
{
    if (!standard.shapes_3D.meshes.count) init_standard_3D_shapes();
    if (shape >= 0 && shape < SHAPE_3D_COUNT)
        draw_mesh_no_culling(standard.shapes_3D.meshes.items[shape]);
}

Model get_standard_shapes()
{
    if (!standard.shapes_3D.meshes.count) init_standard_3D_shapes();
    return standard.shapes_3D;
}

Mesh get_standard_shape(Shape_3D shape)
{
    Mesh mesh = {0};
    if (!standard.shapes_3D.meshes.count) init_standard_3D_shapes();
    if (0 <= shape && shape < SHAPE_3D_COUNT) mesh = standard.shapes_3D.meshes.items[shape];
    return mesh;
}

void draw_fps()
{
    if (!standard.text.default_font.bitmap)
        standard.text.default_font = load_font("assets/RobotoMono-Medium.ttf", DEFAULT_FONT_SIZE);

    standard.text.sb.count = 0;
    int fps = get_avg_fps();
    sb_appendf(&standard.text.sb, "FPS:%d", fps);
    Color color = GREEN;
    if (fps < 30 && fps >= 15) color = ORANGE;
    else if (fps < 15) color = RED;
    draw_text_at_base_ex(standard.text.default_font, standard.text.sb.items, standard.text.sb.count, 20, 42, color);
}

int measure_text(const char *text, size_t text_len)
{
    if (!standard.text.default_font.bitmap)
        standard.text.default_font = load_font("assets/RobotoMono-Medium.ttf", DEFAULT_FONT_SIZE);

    return measure_text_ex(standard.text.default_font, text, text_len);
}

int measure_text_ex(Font font, const char *text, size_t text_len)
{
    size_t width = 0;
    for (size_t i = 0; i < text_len; i++) {
        uint8_t ch = text[i];
        if (!(FIRST_CHAR <= ch && ch < (CHAR_COUNT + FIRST_CHAR))) continue;
        width += font.glyphs[ch-FIRST_CHAR].x_advance;
    }

    return width;
}

void draw_rectangle_rounded(int x, int y, int width, int height, int radius, Color color)
{
    Window window = get_window();
    standard.primitive_2D.push_const.shape_2D = radius>0 ? SHAPE_2D_RECTANGLE_ROUNDED : SHAPE_2D_RECTANGLE;
    standard.primitive_2D.push_const.x = x;
    standard.primitive_2D.push_const.y = y;
    standard.primitive_2D.push_const.width = width;
    standard.primitive_2D.push_const.height = height;
    standard.primitive_2D.push_const.radius = radius;
    standard.primitive_2D.push_const.window_width  = window.width;
    standard.primitive_2D.push_const.window_height = window.height;
    standard.primitive_2D.push_const.color = color_to_uint32_t(color);

    VkCommandBuffer cb = get_command_buffer();
    Rvk_Pipeline pipeline = get_pipeline(PIPELINE_PRIMITIVE_2D);
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline.handle);
    VkShaderStageFlags flags = VK_SHADER_STAGE_FRAGMENT_BIT|VK_SHADER_STAGE_VERTEX_BIT;
    size_t size = sizeof(standard.primitive_2D.push_const);
    vkCmdPushConstants(cb, pipeline.layout, flags, 0, size, &standard.primitive_2D.push_const);
    set_viewport_scissor();
    vkCmdDraw(cb, 6, 1, 0, 0);
}

void draw_rectangle(int x, int y, int width, int height, Color color)
{
    draw_rectangle_rounded(x, y, width, height, 0, color);
}

void draw_rectangle_rounded_texture(Texture_2D texture, int x, int y, int width, int height, int radius)
{
    if (width <= 0)     return;
    if (height <= 0)    return;
    if ((uint32_t)x > window.width)  return;
    if ((uint32_t)y > window.height) return;
    if (x + width < 0)  return;
    if (y + height < 0) return;
    // x = (x < 0) ? 0 : x;
    // y = (y < 0) ? 0 : y;
    // width  = (x + width > window.width)   ? (x + width - window.width ) : width;
    // height = (y + height > window.height) ? (y + height - window.height) : height;

    if(texture.ds == VK_NULL_HANDLE) return;

    standard.primitive_2D_texture.push_const.x            = x;
    standard.primitive_2D_texture.push_const.y            = y;
    standard.primitive_2D_texture.push_const.width        = width;
    standard.primitive_2D_texture.push_const.height       = height;
    standard.primitive_2D_texture.push_const.radius       = radius;
    standard.primitive_2D_texture.push_const.window_width  = window.width;
    standard.primitive_2D_texture.push_const.window_height = window.height;

    VkCommandBuffer cb = get_command_buffer();
    Rvk_Pipeline pipeline = get_pipeline(PIPELINE_PRIMITIVE_2D_TEXTURE);
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline.handle);
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline.layout, 0, 1, &texture.ds, 0, NULL);
    VkShaderStageFlags flags = VK_SHADER_STAGE_FRAGMENT_BIT|VK_SHADER_STAGE_VERTEX_BIT;
    size_t size = sizeof(standard.primitive_2D_texture.push_const);
    vkCmdPushConstants(cb, pipeline.layout, flags, 0, size, &standard.primitive_2D_texture.push_const);
    set_viewport_scissor();
    vkCmdDraw(cb, 6, 1, 0, 0);
}

void draw_circle(int x, int y, int radius, Color color)
{
    Window window = get_window();
    standard.primitive_2D.push_const.shape_2D = SHAPE_2D_CIRCLE;
    standard.primitive_2D.push_const.width  = radius*2;
    standard.primitive_2D.push_const.height = radius*2;
    standard.primitive_2D.push_const.x = x - standard.primitive_2D.push_const.width /2;
    standard.primitive_2D.push_const.y = y - standard.primitive_2D.push_const.height/2;
    standard.primitive_2D.push_const.window_width  = window.width;
    standard.primitive_2D.push_const.window_height = window.height;
    standard.primitive_2D.push_const.color = color_to_uint32_t(color);

    VkCommandBuffer cb = get_command_buffer();
    Rvk_Pipeline pipeline = get_pipeline(PIPELINE_PRIMITIVE_2D);
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline.handle);
    VkShaderStageFlags flags = VK_SHADER_STAGE_FRAGMENT_BIT|VK_SHADER_STAGE_VERTEX_BIT;
    size_t size = sizeof(standard.primitive_2D.push_const);
    vkCmdPushConstants(cb, pipeline.layout, flags, 0, size, &standard.primitive_2D.push_const);
    set_viewport_scissor();
    vkCmdDraw(cb, 6, 1, 0, 0);
}

void set_target_fps(int fps)
{
    if (fps < 1) frame_ctx.time.target = 0.0;
    else frame_ctx.time.target = 1.0 / (double) fps;
    printf("target fps: %02.03f ms\n", (float) frame_ctx.time.target*1000.0f);
}

void update_model_animation_bones(Model model, Model_Animation anim, float frame)
{
    if (!(anim.key_frames.count && model.bones.count)) return;

    size_t curr_frame = frame;
    size_t next_frame = frame + 1;
    float blend = CLAMP(frame - curr_frame, 0.0, 1.0);
    if (curr_frame >= anim.key_frames.count) curr_frame = curr_frame%anim.key_frames.count;
    if (next_frame >= anim.key_frames.count) next_frame = next_frame%anim.key_frames.count;

    Key_Frame key_frame_curr = anim.key_frames.items[curr_frame];
    Key_Frame key_frame_next = anim.key_frames.items[next_frame];

    Matrix bind_pose_matrix = {0};
    Matrix curr_pose_matrix = {0};

    for (size_t i = 0; i < model.bones.count; i++) {
        Bone *bone = &model.bones.items[i];
        Transform curr_t = key_frame_curr.items[i];
        Transform next_t = key_frame_next.items[i];

        /* store the current pose */
        bone->curr_pose.translation = Vector3Lerp(curr_t.translation, next_t.translation, blend);
        bone->curr_pose.rotation    = QuaternionSlerp(curr_t.rotation, next_t.rotation, blend);
        bone->curr_pose.scale       = Vector3Lerp(curr_t.scale, next_t.scale, blend);

        /* bind pose matrix */
        Matrix translate = MatrixTranslate(bone->bind_pose.translation.x,
                                           bone->bind_pose.translation.y,
                                           bone->bind_pose.translation.z);
        Matrix rotate    = QuaternionToMatrix(bone->bind_pose.rotation);
        Matrix scale     = MatrixScale(bone->bind_pose.scale.x,
                                       bone->bind_pose.scale.y,
                                       bone->bind_pose.scale.z);

        bind_pose_matrix = MatrixMultiply(MatrixMultiply(scale, rotate), translate); // order -> S R T

        /* current pose matrix */
        translate = MatrixTranslate(bone->curr_pose.translation.x,
                                    bone->curr_pose.translation.y,
                                    bone->curr_pose.translation.z);
        rotate    = QuaternionToMatrix(bone->curr_pose.rotation);
        scale     = MatrixScale(bone->curr_pose.scale.x,
                                bone->curr_pose.scale.y,
                                bone->curr_pose.scale.z);
        curr_pose_matrix = MatrixMultiply(MatrixMultiply(scale, rotate), translate); // order -> S R T

        /* runtime bone matrix */
        bone->matrix = MatrixMultiply(MatrixInvert(bind_pose_matrix), curr_pose_matrix);
    }
}

void update_model_animation_bones_ex(Model model, Model_Animation anim0, float frame0, Model_Animation anim1, float frame1, float blend)
{
    if (!(anim0.key_frames.count &&
          anim1.key_frames.count &&
          model.bones.count &&
          0 <= blend && blend <= 1.0)) return;

    /* anim0 */
    size_t curr_frame0 = frame0;
    size_t next_frame0 = frame0 + 1;
    float blend0 = CLAMP(frame0 - curr_frame0, 0.0, 1.0);
    if (curr_frame0 >= anim0.key_frames.count) curr_frame0 = curr_frame0%anim0.key_frames.count;
    if (next_frame0 >= anim0.key_frames.count) next_frame0 = next_frame0%anim0.key_frames.count;
    Key_Frame key_frame0_curr = anim0.key_frames.items[curr_frame0];
    Key_Frame key_frame0_next = anim0.key_frames.items[next_frame0];

    /* anim1 */
    size_t curr_frame1 = frame1;
    size_t next_frame1 = frame1 + 1;
    float blend1 = CLAMP(frame1 - curr_frame1, 0.0, 1.0);
    if (curr_frame1 >= anim1.key_frames.count) curr_frame1 = curr_frame1%anim1.key_frames.count;
    if (next_frame1 >= anim1.key_frames.count) next_frame1 = next_frame1%anim1.key_frames.count;
    Key_Frame key_frame1_curr = anim1.key_frames.items[curr_frame1];
    Key_Frame key_frame1_next = anim1.key_frames.items[next_frame1];

    Matrix bind_pose_matrix = {0};
    Matrix curr_pose_matrix = {0};

    for (size_t i = 0; i < model.bones.count; i++) {
        Bone *bone = &model.bones.items[i];

        /* RTS for blend0 */
        Transform curr_t0 = key_frame0_curr.items[i];
        Transform next_t0 = key_frame0_next.items[i];
        Vector3 translation0 = Vector3Lerp(curr_t0.translation, next_t0.translation, blend0);
        Quaternion rotation0 = QuaternionSlerp(curr_t0.rotation, next_t0.rotation, blend0);
        Vector3 scale0       = Vector3Lerp(curr_t0.scale, next_t0.scale, blend0);

        /* RTS for blend1 */
        Transform curr_t1 = key_frame1_curr.items[i];
        Transform next_t1 = key_frame1_next.items[i];
        Vector3 translation1 = Vector3Lerp(curr_t1.translation, next_t1.translation, blend1);
        Quaternion rotation1 = QuaternionSlerp(curr_t1.rotation, next_t1.rotation, blend1);
        Vector3 scale1       = Vector3Lerp(curr_t1.scale, next_t1.scale, blend1);

        /* store the current pose */
        bone->curr_pose.translation = Vector3Lerp(translation0, translation1, blend);
        bone->curr_pose.rotation    = QuaternionSlerp(rotation0, rotation1, blend);
        bone->curr_pose.scale       = Vector3Lerp(scale0, scale1, blend);

        /* current pose matrix */
        Matrix translate = MatrixTranslate(bone->curr_pose.translation.x,
                                           bone->curr_pose.translation.y,
                                           bone->curr_pose.translation.z);
        Matrix rotate    = QuaternionToMatrix(bone->curr_pose.rotation);
        Matrix scale     = MatrixScale(bone->curr_pose.scale.x,
                                       bone->curr_pose.scale.y,
                                       bone->curr_pose.scale.z);
        curr_pose_matrix = MatrixMultiply(MatrixMultiply(scale, rotate), translate); // order -> S R T

        /* bind pose matrix */
        translate = MatrixTranslate(bone->bind_pose.translation.x,
                                    bone->bind_pose.translation.y,
                                    bone->bind_pose.translation.z);
        rotate    = QuaternionToMatrix(bone->bind_pose.rotation);
        scale     = MatrixScale(bone->bind_pose.scale.x,
                                bone->bind_pose.scale.y,
                                bone->bind_pose.scale.z);
        bind_pose_matrix = MatrixMultiply(MatrixMultiply(scale, rotate), translate); // order -> S R T


        /* runtime bone matrix */
        bone->matrix = MatrixMultiply(MatrixInvert(bind_pose_matrix), curr_pose_matrix);
    }
}

void update_model_animation_vertex_buffers(Model model)
{
    for (size_t i = 0; i < model.meshes.count; i++) {
        Mesh *mesh = &model.meshes.items[i];
        Vector3 anim_vertex = {0};
        Vector3 anim_normal = {0};
        size_t bone_index   = 0;
        size_t bone_counter = 0;
        float bone_weight = 0.0f;
        bool buffer_needs_update = false;

        if (!(mesh->cpu.weights.count && mesh->cpu.bone_indices.count)) continue;

        for (size_t p = 0; p < mesh->cpu.positions.count; p++) {
            mesh->cpu.anim_positions.items[p] = (Vector3){0.0f, 0.0f, 0.0f};
            if (mesh->cpu.anim_normals.count)
                mesh->cpu.anim_normals.items[p] = (Vector3){0.0f, 0.0f, 0.0f};

            for (size_t b = 0; b < 4; b++, bone_counter++) {
                bone_weight = mesh->cpu.weights.items[bone_counter];
                bone_index  = mesh->cpu.bone_indices.items[bone_counter];

                if (bone_weight == 0.0f) continue;

                anim_vertex = mesh->cpu.positions.items[p];
                anim_vertex = Vector3Transform(anim_vertex, model.bones.items[bone_index].matrix);
                mesh->cpu.anim_positions.items[p].x += anim_vertex.x*bone_weight;
                mesh->cpu.anim_positions.items[p].y += anim_vertex.y*bone_weight;
                mesh->cpu.anim_positions.items[p].z += anim_vertex.z*bone_weight;
                buffer_needs_update = true;

                if (mesh->cpu.normals.count && mesh->cpu.anim_normals.count) {
                    anim_normal = mesh->cpu.normals.items[p];
                    anim_normal = Vector3Transform(anim_normal, MatrixTranspose(MatrixInvert(model.bones.items[bone_index].matrix)));
                    mesh->cpu.anim_normals.items[p].x += anim_normal.x*bone_weight;
                    mesh->cpu.anim_normals.items[p].y += anim_normal.y*bone_weight;
                    mesh->cpu.anim_normals.items[p].z += anim_normal.z*bone_weight;
                }
            }
        }

        if (buffer_needs_update) {
            // TODO: I should look into whether or not I need barriers here, I think I might not need them...
            size_t size = mesh->cpu.anim_positions.count*sizeof(*mesh->cpu.anim_positions.items);
            memcpy(mesh->gpu.staging_vertex.mapped, mesh->cpu.anim_positions.items, size);
            r_copy_buffer(vk_ctx.device.cmd_buff, mesh->gpu.staging_vertex.info.buffer, mesh->gpu.vertex.info.buffer, size);

            if (mesh->cpu.normals.count) {
                size = mesh->cpu.anim_normals.count*sizeof(*mesh->cpu.anim_normals.items);
                memcpy(mesh->gpu.staging_normal.mapped, mesh->cpu.anim_normals.items, size);
                r_copy_buffer(vk_ctx.device.cmd_buff, mesh->gpu.staging_normal.info.buffer, mesh->gpu.normal.info.buffer, size);
            }
        }
    }
}

void update_model_animation(Model model, Model_Animation anim, float frame)
{
    if (anim.key_frames.count && model.bones.count) {
        update_model_animation_bones(model, anim, frame);
        update_model_animation_vertex_buffers(model);
    }
}

void update_model_animation_ex(Model model, Model_Animation anim0, float frame0, Model_Animation anim1, float frame1, float blend)
{
    if (anim0.key_frames.count && anim1.key_frames.count && model.bones.count &&
        0.0f <= blend && blend <= 1.0f) {
        update_model_animation_bones_ex(model, anim0, frame0, anim1, frame1, blend);
        update_model_animation_vertex_buffers(model);
    }
}

void set_standard_light_pos(Vector3 v)
{
    standard.draw_model.uniform.data.light_pos = (Vector4){v.x, v.y, v.z, 1.0};
}
