#include "my_computer_engine.h"

enum {
    ANIM_TYPE_DANCE,
    ANIM_TYPE_DEATH,
    ANIM_TYPE_IDLE,
    ANIM_TYPE_JUMP,
    ANIM_TYPE_NO,
    ANIM_TYPE_PUNCH,
    ANIM_TYPE_RUNNING,
    ANIM_TYPE_SITTING,
    ANIM_TYPE_STANDING,
    ANIM_TYPE_THUMBSUP,
    ANIM_TYPE_WALKING,
    ANIM_TYPE_WALKJUMP,
    ANIM_TYPE_WAVE,
    ANIM_TYPE_YES,
    ANIM_TYPE_COUNT,
} Animation_Type;

typedef struct {
    struct {
        size_t index;
        float time;
    } anim;

    Model model;
    Model_Animations anims;
    Vector3 position;
    Vector3 heading;
    float rotation;
} Robot;

Robot create_robot()
{
    Robot robot = {0};
    robot.model = load_model_gltf("assets/robot.glb");
    robot.anims = load_model_animations_gltf("assets/robot.glb");
    robot.anim.index = ANIM_TYPE_IDLE;
    robot.heading  = (Vector3){0.0, 0.0, -1.0};
    robot.position = (Vector3){0.0, 0.0, 0.0};
    return robot;
}

Camera camera = {
    .position = {20.0f, 20.0f, 20.0f},
    .target   = {0.0f, 0.0f, 0.0f},
    .up       = {0.0f, 1.0f, 0.0f},
    .fovy     = 45.0f,
};

#define SPEED 10.0f
#define ROT_SPEED 4.0f

int main()
{
    init_window(1600, 900, "example animation blend - WIP");
    Robot robot = create_robot();

    while (!window_should_close()) {
        float dt = get_frame_time();

        /* input */
        //update_camera_free(&camera);

        robot.anim.index = ANIM_TYPE_IDLE;
        float forward_backward = 0.0;
        if (is_key_down(KEY_W)) {
            forward_backward = 1.0;
        }
        if (is_key_down(KEY_S)) {
            forward_backward = -1.0;
        }
        if (is_key_down(KEY_A)) {
            robot.rotation += dt*ROT_SPEED;
            Vector3 up = (Vector3){0.0f, 1.0, 0.0};
            robot.heading = Vector3RotateByAxisAngle(robot.heading, up, dt*ROT_SPEED);
            robot.heading = Vector3Normalize(robot.heading);
            robot.anim.index = ANIM_TYPE_WALKING;
        }
        if (is_key_down(KEY_D)) {
            robot.rotation += -dt*ROT_SPEED;
            Vector3 up = (Vector3){0.0f, 1.0, 0.0};
            robot.heading = Vector3RotateByAxisAngle(robot.heading, up, -dt*ROT_SPEED);
            robot.heading = Vector3Normalize(robot.heading);
            robot.anim.index = ANIM_TYPE_WALKING;
        }
        if (forward_backward != 0.0) {
            Vector3 velocity = Vector3Scale(robot.heading, dt*SPEED*forward_backward);
            robot.position = Vector3Add(robot.position, velocity);
            robot.anim.index = ANIM_TYPE_RUNNING;
        }
        if (is_key_down(KEY_SPACE))
            robot.anim.index = ANIM_TYPE_JUMP;

        robot.anim.time += dt;
        update_model_animation(robot.model, robot.anims.items[robot.anim.index], robot.anim.time*60);

        /* drawing */
        begin_drawing(BLACK); {
            begin_mode_3D(camera); {
                push_matrix();
                    translate(robot.position.x, robot.position.y, robot.position.z);
                    rotate_y(robot.rotation);
                    rotate_y(M_PI); // rotating the mesh forward
                    draw_model(robot.model);
                pop_matrix();

                rotate_x(M_PI/2.0f);
                scale(50, 50, 50);
                draw_shape_3D(SHAPE_3D_QUAD);
            } end_mode_3D();
            draw_fps();
        } end_drawing();
    }

    unload_model(robot.model);
    close_window();
    return 0;
}
