#include "my_computer_engine.h"

typedef enum {
    ANIM_TYPE_IDLE_3                   ,
    ANIM_TYPE_JUMP_END                 ,
    ANIM_TYPE_PHONEMES_C_G_D_K_N_S_T   ,
    ANIM_TYPE_JUMP_FWD                 ,
    ANIM_TYPE_WALK_STAIRWAY_ROOT       ,
    ANIM_TYPE_PHONEMES_E               ,
    ANIM_TYPE_PHONEMES_STAND           ,
    ANIM_TYPE_WALK                     ,
    ANIM_TYPE_INSPECT_GROUND_END       ,
    ANIM_TYPE_JUMP_FALLING             ,
    ANIM_TYPE_INSPECT_GROUND_START     ,
    ANIM_TYPE_PHONEMES_I_D_TH          ,
    ANIM_TYPE_CLIMB_LOW                ,
    ANIM_TYPE_iDLE_2                   ,
    ANIM_TYPE_JUMP_LOOP                ,
    ANIM_TYPE_PHONEMES_A_I             ,
    ANIM_TYPE_IDLE_TO_SIT              ,
    ANIM_TYPE_CYCLE_TALKING            ,
    ANIM_TYPE_ACTION_BUTTON_CLICK      ,
    ANIM_TYPE_ACTION_BUTTON_OPEN_DOOR  ,
    ANIM_TYPE_IDLE                     ,
    ANIM_TYPE_PHONEMES_U               ,
    ANIM_TYPE_WALK_STAIRWAY_DOWN_ROOT  ,
    ANIM_TYPE_INSPECT_GROUND_LOOP      ,
    ANIM_TYPE_PHONEMES_M_P_B           ,
    ANIM_TYPE_SIT_TO_IDLE              ,
    ANIM_TYPE_SIT_IDLE                 ,
    ANIM_TYPE_PHONEMES_O               ,
    ANIM_TYPE_RUN                      ,
    ANIM_TYPE_PHONEMES_F_V_D_TH        ,
    ANIM_TYPE_CLIMB_HIGH               ,
    ANIM_TYPE_JUMP_START               ,
    ANIM_TYPE_WALK_FAST                ,
    ANIM_TYPE_EXPRESSIONS_ANGRY        ,
    ANIM_TYPE_EXPRESSIONS_BLINKING     ,
} Anim_Type;

typedef enum {
    ANIM_STATE_IDLE,
    ANIM_STATE_IDLE_TO_WALK,
    ANIM_STATE_WALK,
    ANIM_STATE_WALK_TO_IDLE,
    ANIM_STATE_COUNT,
} Anim_State;

enum {
    CAMERA_MODE_CHARACTER,
    CAMERA_MODE_FREE,
    CAMERA_MODE_COUNT,
} camera_mode = 0;

#define ROT_SPEED   3.0f
#define TRANS_SPEED 1.0f
#define BLEND_TIMEOUT  1.0f

Anim_State get_anim_state(Anim_State current, bool moving, bool blending)
{
    //anim_state == ANIM_STATE_IDLE_TO_WALK || anim_state == ANIM_STATE_WALK_TO_IDLE

    switch (current) {
    case ANIM_STATE_IDLE:
        return (moving) ? ANIM_STATE_IDLE_TO_WALK : ANIM_STATE_IDLE;
    case ANIM_STATE_IDLE_TO_WALK:
        if (blending) {
            return ANIM_STATE_IDLE_TO_WALK;
        } else {
            if (moving) {
                return ANIM_STATE_WALK;
            } else {
                return ANIM_STATE_WALK_TO_IDLE;
            }
        }
    case ANIM_STATE_WALK:
        return (moving) ? ANIM_STATE_WALK : ANIM_STATE_WALK_TO_IDLE;
    case ANIM_STATE_WALK_TO_IDLE:
        if (blending) {
            return ANIM_STATE_WALK_TO_IDLE;
        } else {
            if (moving) {
                return ANIM_STATE_IDLE_TO_WALK;
            } else {
                return ANIM_STATE_IDLE;
            }
        }
    default: UNREACHABLE("anim_state_transition");
    }
}

int main()
{
    init_window(1600, 900, "example animation blending");

    Model model = load_model_gltf("assets/low_poly_girl/scene.gltf");
    Model_Animations anims = load_model_animations_gltf("assets/low_poly_girl/scene.gltf");
    Model_Animation anim0 = anims.items[ANIM_TYPE_IDLE];
    Model_Animation anim1 = anims.items[ANIM_TYPE_IDLE];
    Anim_State anim_state = ANIM_STATE_IDLE;
    float anim_time = 0.0f;
    float rotation_y = 0.0f;
    Vector3 position = {0.0f, 0.0f, 0.0f};
    bool moving = false;
    float blend_timer = 0.0f;
    bool blending = false;

    Camera camera = {
        .position = {3.0f, 3.0f, 3.0f},
        .target   = {0.0f, 0.0f, 0.0f},
        .up       = {0.0f, 1.0f, 0.0f},
        .fovy     = 45.0f,
    };

    while (!window_should_close()) {
        float dt = get_frame_time();
        anim_time += dt;

        /* input */
        if (is_key_pressed(KEY_SPACE)) camera_mode = (camera_mode + 1)%CAMERA_MODE_COUNT;

        if (camera_mode == CAMERA_MODE_FREE) {
            update_camera_free(&camera);
        } else if (camera_mode == CAMERA_MODE_CHARACTER) {
            Vector3 heading = {0.0f, 0.0f, -1.0};
            Vector3 up = {0.0f, 1.0f, 0.0f};
            moving = false;
            if (is_key_down(KEY_A)) {
                rotation_y +=  dt*ROT_SPEED;
                moving = true;
            }
            if (is_key_down(KEY_D)) {
                rotation_y += -dt*ROT_SPEED;
                moving = true;
            }
            heading = Vector3Normalize(Vector3RotateByAxisAngle(heading, up, rotation_y));
            if (is_key_down(KEY_W)) {
                Vector3 velocity = Vector3Scale(heading, dt*TRANS_SPEED);
                position = Vector3Add(position, velocity);
                moving = true;
            }
            if (is_key_down(KEY_S)) {
                Vector3 velocity = Vector3Scale(heading, -dt*TRANS_SPEED);
                position = Vector3Add(position, velocity);
                moving = true;
            }
        }

        if (blending) {
            blend_timer += dt;
            if (blend_timer > BLEND_TIMEOUT) {
                blending = false;
                blend_timer = 0.0f;
            }
        }

        anim_state = get_anim_state(anim_state, moving, blending);
        if (anim_state == ANIM_STATE_IDLE_TO_WALK || anim_state == ANIM_STATE_WALK_TO_IDLE) {
            blending = true;
        }

        switch (anim_state) {
        case ANIM_STATE_IDLE:
            anim0 = anims.items[ANIM_TYPE_IDLE];
            update_model_animation(model, anim0, anim_time*60);
        break;
        case ANIM_STATE_IDLE_TO_WALK:
            anim0 = anims.items[ANIM_TYPE_IDLE];
            anim1 = anims.items[ANIM_TYPE_WALK];
            update_model_animation_ex(model, anim0, anim_time*60, anim1, anim_time*60, blend_timer);
        break;
        case ANIM_STATE_WALK:
            anim0 = anims.items[ANIM_TYPE_WALK];
            update_model_animation(model, anim0, anim_time*60);
        break;
        case ANIM_STATE_WALK_TO_IDLE:
            anim0 = anims.items[ANIM_TYPE_WALK];
            anim1 = anims.items[ANIM_TYPE_IDLE];
            update_model_animation_ex(model, anim0, anim_time*60, anim1, anim_time*60, blend_timer);
        break;
        default: UNREACHABLE("anim_state_transition");
        }

        /* drawing */
        begin_drawing(BLACK);
            begin_mode_3D(camera);
                push_matrix();
                    translate(position.x, position.y, position.z);
                    rotate_y(rotation_y + M_PI);
                    draw_model(model);
                pop_matrix();

                scale(15, 15, 15);
                rotate_x(M_PI/2.0);
                draw_shape_3D(SHAPE_3D_QUAD);
            end_mode_3D();
        end_drawing();
    }

    unload_model(model);
    close_window();
    return 0;
}
