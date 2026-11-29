#include "../external/cgltf.h"

const char *cgltf_res_to_str(cgltf_result res)
{
    switch (res) {
    case cgltf_result_success:         return "success";
    case cgltf_result_data_too_short:  return "data_too_short";
    case cgltf_result_unknown_format:  return "unknown_format";
    case cgltf_result_invalid_json:    return "invalid_json";
    case cgltf_result_invalid_gltf:    return "invalid_gltf";
    case cgltf_result_invalid_options: return "invalid_options";
    case cgltf_result_file_not_found:  return "file_not_found";
    case cgltf_result_io_error:        return "io_error";
    case cgltf_result_out_of_memory:   return "out_of_memory";
    case cgltf_result_legacy_gltf:     return "legacy_gltf";
    default:
        assert(0 && "unreachable");
    }
}

const char *cgltf_attr_type_to_str(cgltf_attribute_type attr_type)
{
    switch (attr_type) {
    case cgltf_attribute_type_position: return "position";
    case cgltf_attribute_type_normal:   return "normal";
    case cgltf_attribute_type_tangent:  return "tangent";
    case cgltf_attribute_type_texcoord: return "texcoord";
    case cgltf_attribute_type_color:    return "color";
    case cgltf_attribute_type_joints:   return "joints";
    case cgltf_attribute_type_weights:  return "weights";
    case cgltf_attribute_type_custom:   return "custom";
    case cgltf_attribute_type_invalid:  return "invalid";
    default:                            return "unknown attribute";
    }
}

#define GLTF_ATTR_PTR(accessor_ptr, out_type) \
    (out_type *)(accessor_ptr)->buffer_view->buffer->data + \
    (accessor_ptr)->buffer_view->offset / sizeof(out_type) + \
    (accessor_ptr)->offset / sizeof(out_type)

void populate_attributes(Mesh *mesh, cgltf_attribute attribute)
{
    switch (attribute.type) {
    case cgltf_attribute_type_position:
        assert(attribute.data->type == cgltf_type_vec3);
        float *positions = GLTF_ATTR_PTR(attribute.data, float);
        for (size_t i = 0; i < attribute.data->count; i++) {
            Vector3 position = {positions[i*3+0], positions[i*3+1], positions[i*3+2]};
            da_append(&mesh->cpu.positions, position);
        }
    break;
    case cgltf_attribute_type_normal:
        assert(attribute.data->type == cgltf_type_vec3);
        float *normals = GLTF_ATTR_PTR(attribute.data, float);
        for (size_t i = 0; i < attribute.data->count; i++) {
            Vector3 normal = {normals[i*3+0], normals[i*3+1], normals[i*3+2]};
            da_append(&mesh->cpu.normals, normal);
        }
    break;
    case cgltf_attribute_type_tangent:
        assert(attribute.data->type == cgltf_type_vec4);
        float *tangets = GLTF_ATTR_PTR(attribute.data, float);
        for (size_t i = 0; i < attribute.data->count; i++) {
            Vector4 tanget = {tangets[i*4+0], tangets[i*4+1], tangets[i*4+2], tangets[i*4+3]};
            da_append(&mesh->cpu.tangets, tanget);
        }
    break;
    case cgltf_attribute_type_texcoord:
        assert(attribute.data->type == cgltf_type_vec2);
        float *uvs = GLTF_ATTR_PTR(attribute.data, float);
        for (size_t i = 0; i < attribute.data->count; i++) {
            Vector2 uv = {uvs[i*2+0], uvs[i*2+1]};
            da_append(&mesh->cpu.uvs, uv);
        }
    break;
    case cgltf_attribute_type_color:
        assert(attribute.data->type == cgltf_type_vec3 || attribute.data->type == cgltf_type_vec4);
        // TODO: may want to handle component type 32f and r_8u
        assert(attribute.data->component_type == cgltf_component_type_r_32f);
        float *colors = GLTF_ATTR_PTR(attribute.data, float);
        for (size_t i = 0; i < attribute.data->count; i++) {
            Color c = {0};
            uint32_t color = 0;
            if (attribute.data->type == cgltf_type_vec3) {
                c.r = colors[i*3+0]*255;
                c.g = colors[i*3+1]*255;
                c.b = colors[i*3+2]*255;
                c.a = 255;
                color = color_to_uint32_t(c);
            } else if (attribute.data->type == cgltf_type_vec4) {
                c.r = colors[i*4+0]*255;
                c.g = colors[i*4+1]*255;
                c.b = colors[i*4+2]*255;
                c.a = colors[i*4+3]*255;
                color = color_to_uint32_t(c);
            }
            da_append(&mesh->cpu.colors, color);
        }
    break;
    case cgltf_attribute_type_joints:
        assert(attribute.data->type == cgltf_type_vec4);

        if (attribute.data->component_type == cgltf_component_type_r_8u) {
            uint8_t *joints = GLTF_ATTR_PTR(attribute.data, uint8_t);
            for (size_t i = 0; i < attribute.data->count; i++) {
                da_append(&mesh->cpu.bone_indices, joints[i*4+0]);
                da_append(&mesh->cpu.bone_indices, joints[i*4+1]);
                da_append(&mesh->cpu.bone_indices, joints[i*4+2]);
                da_append(&mesh->cpu.bone_indices, joints[i*4+3]);
            }

        } else if (attribute.data->component_type == cgltf_component_type_r_16u) {
            uint16_t *joints = GLTF_ATTR_PTR(attribute.data, uint16_t);
            for (size_t i = 0; i < attribute.data->count; i++) {
                da_append(&mesh->cpu.bone_indices, joints[i*4+0]);
                da_append(&mesh->cpu.bone_indices, joints[i*4+1]);
                da_append(&mesh->cpu.bone_indices, joints[i*4+2]);
                da_append(&mesh->cpu.bone_indices, joints[i*4+3]);
            }
        } else {
            assert(0 && "attribute type needs to be 8 or 16 bit for joints (bones)");
        }
    break;
    case cgltf_attribute_type_weights:
        assert(attribute.data->type == cgltf_type_vec4);
        for (size_t i = 0; i < attribute.data->count; i++) {
            Vector4 w = {0};
            if (attribute.data->component_type == cgltf_component_type_r_8u) {
                uint8_t *weights = GLTF_ATTR_PTR(attribute.data, uint8_t);
                w.x = weights[i*4+0]/255.0f;
                w.y = weights[i*4+1]/255.0f;
                w.z = weights[i*4+2]/255.0f;
                w.w = weights[i*4+3]/255.0f;
            } else if (attribute.data->component_type == cgltf_component_type_r_16u) {
                uint16_t *weights = GLTF_ATTR_PTR(attribute.data, uint16_t);
                w.x = weights[i*4+0]/65535.0f;
                w.y = weights[i*4+1]/65535.0f;
                w.z = weights[i*4+2]/65535.0f;
                w.w = weights[i*4+3]/65535.0f;
            } else if (attribute.data->component_type == cgltf_component_type_r_32f) {
                float *weights = GLTF_ATTR_PTR(attribute.data, float);
                w.x = weights[i*4+0];
                w.y = weights[i*4+1];
                w.z = weights[i*4+2];
                w.w = weights[i*4+3];
            }
            da_append(&mesh->cpu.weights, w.x);
            da_append(&mesh->cpu.weights, w.y);
            da_append(&mesh->cpu.weights, w.z);
            da_append(&mesh->cpu.weights, w.w);
        }
    break;
    case cgltf_attribute_type_custom:
    case cgltf_attribute_type_invalid:
    default:
        printf("attribute %s unsupported\n", cgltf_attr_type_to_str(attribute.type));
        assert(0);
    }
}

Bones load_gltf_bones(cgltf_skin skin)
{
    Bones bones = {0};

    for (size_t i  = 0; i < skin.joints_count; i++) {
        Bone bone = {.matrix = MatrixIdentity()};

        /* bone name */
        cgltf_node node = *skin.joints[i];
        if (node.name != NULL) snprintf(bone.name, sizeof(bone.name), "%s", node.name);

        /* determine parent */
        int parent_idx = -1;
        cgltf_node *ancestor = node.parent;
        while (ancestor != NULL && parent_idx == -1) {
            for (size_t j = 0; j < skin.joints_count; j++) {
                if (skin.joints[j] == ancestor) {
                    parent_idx = j;
                    break;
                }
            }
            if (parent_idx == -1) ancestor = ancestor->parent;
        }
        bone.parent = parent_idx;

        /* base pose */
        Matrix bind_matrix = {0};
        cgltf_float inverse_bind_transform[16] = {0};

        if ((skin.inverse_bind_matrices) &&
            (skin.inverse_bind_matrices->count >= skin.joints_count) &&
            cgltf_accessor_read_float(skin.inverse_bind_matrices, i, inverse_bind_transform, 16)) {
            Matrix inverse_bind_matrix = {
                inverse_bind_transform[0], inverse_bind_transform[4], inverse_bind_transform[8],  inverse_bind_transform[12],
                inverse_bind_transform[1], inverse_bind_transform[5], inverse_bind_transform[9],  inverse_bind_transform[13],
                inverse_bind_transform[2], inverse_bind_transform[6], inverse_bind_transform[10], inverse_bind_transform[14],
                inverse_bind_transform[3], inverse_bind_transform[7], inverse_bind_transform[11], inverse_bind_transform[15]
            };
            bind_matrix = MatrixInvert(inverse_bind_matrix);
        } else {
            cgltf_float world_transform[16] = {0};
            cgltf_node_transform_world(skin.joints[i], world_transform);
            Matrix world_matrix = {
                world_transform[0], world_transform[4], world_transform[8],  world_transform[12],
                world_transform[1], world_transform[5], world_transform[9],  world_transform[13],
                world_transform[2], world_transform[6], world_transform[10], world_transform[14],
                world_transform[3], world_transform[7], world_transform[11], world_transform[15]
            };
            bind_matrix = world_matrix;
        }
        MatrixDecompose(bind_matrix, &bone.bind_pose.translation, &bone.bind_pose.rotation, &bone.bind_pose.scale);

        da_append(&bones, bone);
    }

    return bones;
}


Model load_model_gltf_into_memory(const char *file_path)
{
    Model model = {0};
    String_Builder sb = {0};
    if (!read_entire_file(file_path, &sb)) return model;

    cgltf_data *data = NULL;
    cgltf_options options = {0};
    cgltf_result res = cgltf_parse(&options, sb.items, sb.count, &data);
    if (res != cgltf_result_success) {
        printf("gltf error %s, for file %s\n", cgltf_res_to_str(res), file_path);
        goto end;
    }

    res = cgltf_load_buffers(&options, data, file_path);
    if (res != cgltf_result_success) {
        printf("gltf error %s, while loading buffers\n", cgltf_res_to_str(res));
        goto end;
    }

    /* we need to populate the image type (SRGB for base color, UNORM for other).
     * loading the image doesn't give us the type, but instead the primitive gives us this info,
     * so we reserve some memory ahead of time */
    da_reserve(&model.images, data->images_count);

    for (size_t m = 0; m < data->meshes_count; m++) {
        for (size_t p = 0; p < data->meshes[m].primitives_count; p++) {
            Mesh mesh = {0};
            cgltf_primitive primitive = data->meshes[m].primitives[p];
            assert(primitive.type == cgltf_primitive_type_triangles);
            for (size_t a = 0; a < primitive.attributes_count; a++) {
                cgltf_attribute attribute = primitive.attributes[a];
                populate_attributes(&mesh, attribute);
            }

            /* base color */
            Color color = {
                .r = primitive.material->pbr_metallic_roughness.base_color_factor[0]*255,
                .g = primitive.material->pbr_metallic_roughness.base_color_factor[1]*255,
                .b = primitive.material->pbr_metallic_roughness.base_color_factor[2]*255,
                .a = primitive.material->pbr_metallic_roughness.base_color_factor[3]*255,
            };
            mesh.material.color = color;

            /* various texture indices */
            cgltf_texture *texture = NULL;

            /* albedo texture */
            texture = primitive.material->pbr_metallic_roughness.base_color_texture.texture;
            if (texture) {
                size_t index = cgltf_image_index(data, texture->image);
                mesh.material.albedo_image_index = index;
                model.images.items[index].type = IMAGE_TYPE_SRGB;
                mesh.material.mask |= 1<<MATERIAL_ALBEDO;
            }

            /* normal texture */
            texture = primitive.material->normal_texture.texture;
            if (texture) {
                size_t index = cgltf_image_index(data, texture->image);
                mesh.material.normal_image_index = index;
                model.images.items[index].type = IMAGE_TYPE_UNORM;
                mesh.material.mask |= 1<<MATERIAL_NORMAL;
            }

            texture = primitive.material->pbr_metallic_roughness.metallic_roughness_texture.texture;
            if (texture) {
                size_t index = cgltf_image_index(data, texture->image);
                mesh.material.metallic_roughness_image_index = index;
                model.images.items[index].type = IMAGE_TYPE_UNORM;
                mesh.material.mask |= 1<<MATERIAL_METALLIC_ROUGHNESS;
            }

            if (mesh.material.mask == 0) mesh.material.mask = 1<<MATERIAL_NO_TEXTURES;

            /* grab indices */
            if (primitive.indices->component_type == cgltf_component_type_r_16u) {
                uint16_t *indices = GLTF_ATTR_PTR(primitive.indices, uint16_t);
                for (size_t i = 0; i < primitive.indices->count; i++)
                    da_append(&mesh.cpu.indices, indices[i]);
            } else if (primitive.indices->component_type == cgltf_component_type_r_32u) {
                uint32_t *indices = GLTF_ATTR_PTR(primitive.indices, uint32_t);
                for (size_t i = 0; i < primitive.indices->count; i++)
                    da_append(&mesh.cpu.indices, indices[i]);
            } else {
                printf("index component type %d unsupported\n", primitive.indices->component_type);
                assert(0);
            }

            da_append(&model.meshes, mesh);
        }
    }

    /* get the path prefix to the gltf (i.e. string up to and including the last '/') */
    String_View sv = sv_from_cstr(file_path);
    size_t char_path_count = 0;
    do {
        String_View lhs = sv_chop_by_delim(&sv, '/');
        if (sv.count) {
            char_path_count += lhs.count;
            char_path_count += 1; // include count for '/' charcter
        }
    } while (sv.count);
    String_View path_prefix = sv_from_parts(file_path, char_path_count);

    /* load images */
    size_t checkpoint = temp_save(); {
        for (size_t i = 0; i < data->images_count; i++) {
            const char *asset_name = NULL;
            if (data->images[i].uri)       asset_name = data->images[i].uri;
            else if (data->images[i].name) asset_name = temp_sprintf("%s.png", data->images[i].name);
            else                           assert(0 && "image name and uri unspecified");
            Image image = load_image(temp_sprintf(SV_Fmt"%s", SV_Arg(path_prefix), asset_name));
            image.type = model.images.items[i].type;
            da_append(&model.images, image);
        }
    } temp_rewind(checkpoint);

    /* load animation data */
    if (data->skins_count > 0) {
        model.bones = load_gltf_bones(data->skins[0]);
        if (data->skins_count > 1) printf("WARNING: skin count > 1, only 1 supported\n");
    }

    // TODO: may need to check if mesh was not given any bone assignment, but is a child of a bone node.

end:
    sb_free(sb);
    cgltf_free(data);

    return model;
}

Model load_model_gltf(const char *file_path)
{
    Model model = load_model_gltf_into_memory(file_path);
    load_model_gpu(&model);
    return model;
}

bool get_pose_at_time_gltf(cgltf_interpolation_type interp_type, cgltf_accessor *input, cgltf_accessor *output, float time, void *data)
{
    if (interp_type >= cgltf_interpolation_type_max_enum) return false;

    float t_start = 0.0f;
    float t_end   = 0.0f;
    size_t key_frame = 0;
    bool found = false;

    for (size_t i = 0; i < input->count - 1; i++) {
        cgltf_bool r1 = cgltf_accessor_read_float(input, i, &t_start, 1);
        if (!r1) return false;
        cgltf_bool r2 = cgltf_accessor_read_float(input, i + 1, &t_end, 1);
        if (!r2) return false;

        if ((t_start <= time) && (time < t_end)) {
            key_frame = i;
            found = true;
            break;
        }
    }

    if (!found && input->count >= 2) {
        key_frame = input->count - 2;
        float t_first = 0.0f;
        if (!cgltf_accessor_read_float(input, 0, &t_first, 1)) return false;
        if (time < t_first) key_frame = 0;
        if (!cgltf_accessor_read_float(input, key_frame, &t_start, 1)) return false;
        if (!cgltf_accessor_read_float(input, key_frame + 1, &t_end, 1)) return false;
    }

    if (FloatEquals(t_end, t_start)) interp_type = cgltf_interpolation_type_step;

    float duration = fmaxf(t_end - t_start, 0.000001f);
    float t = (time - t_start)/duration;
    t = (t < 0.0f) ? 0.0f : t;
    t = (t > 1.0f) ? 1.0f : t;

    if (output->component_type != cgltf_component_type_r_32f) return false;

    if (output->type == cgltf_type_vec3) {
        switch (interp_type) {
        case cgltf_interpolation_type_step: {
            float tmp[3] = { 0.0f };
            cgltf_accessor_read_float(output, key_frame, tmp, 3);
            Vector3 v1 = {tmp[0], tmp[1], tmp[2]};
            Vector3 *r = (Vector3 *)data;

            *r = v1;
        } break;
        case cgltf_interpolation_type_linear: {
            float tmp[3] = { 0.0f };
            cgltf_accessor_read_float(output, key_frame, tmp, 3);
            Vector3 v1 = {tmp[0], tmp[1], tmp[2]};
            cgltf_accessor_read_float(output, key_frame+1, tmp, 3);
            Vector3 v2 = {tmp[0], tmp[1], tmp[2]};
            Vector3 *r = (Vector3 *)data;

            *r = Vector3Lerp(v1, v2, t);
        } break;
        case cgltf_interpolation_type_cubic_spline: {
            float tmp[3] = { 0.0f };
            cgltf_accessor_read_float(output, 3*key_frame+1, tmp, 3);
            Vector3 v1 = {tmp[0], tmp[1], tmp[2]};
            cgltf_accessor_read_float(output, 3*key_frame+2, tmp, 3);
            Vector3 tangent1 = {tmp[0], tmp[1], tmp[2]};
            cgltf_accessor_read_float(output, 3*(key_frame+1)+1, tmp, 3);
            Vector3 v2 = {tmp[0], tmp[1], tmp[2]};
            cgltf_accessor_read_float(output, 3*(key_frame+1), tmp, 3);
            Vector3 tangent2 = {tmp[0], tmp[1], tmp[2]};
            Vector3 *r = (Vector3 *)data;

            *r = Vector3CubicHermite(v1, tangent1, v2, tangent2, t);
        } break;
        default: break;
        }
    } else if (output->type == cgltf_type_vec4) {
        switch (interp_type) {
        case cgltf_interpolation_type_step: {
            float tmp[4] = { 0.0f };
            cgltf_accessor_read_float(output, key_frame, tmp, 4);
            Vector4 v1 = {tmp[0], tmp[1], tmp[2], tmp[3]};
            Vector4 *r = (Vector4 *)data;

            *r = v1;
        } break;
        case cgltf_interpolation_type_linear: {
            float tmp[4] = { 0.0f };
            cgltf_accessor_read_float(output, key_frame, tmp, 4);
            Vector4 v1 = {tmp[0], tmp[1], tmp[2], tmp[3]};
            cgltf_accessor_read_float(output, key_frame+1, tmp, 4);
            Vector4 v2 = {tmp[0], tmp[1], tmp[2], tmp[3]};
            Vector4 *r = (Vector4 *)data;

            *r = QuaternionSlerp(v1, v2, t);
        } break;
        case cgltf_interpolation_type_cubic_spline: {
            float tmp[4] = { 0.0f };
            cgltf_accessor_read_float(output, 3*key_frame+1, tmp, 4);
            Vector4 v1 = {tmp[0], tmp[1], tmp[2], tmp[3]};
            cgltf_accessor_read_float(output, 3*key_frame+2, tmp, 4);
            Vector4 out_tangent_1 = {tmp[0], tmp[1], tmp[2], 0.0f};
            cgltf_accessor_read_float(output, 3*(key_frame+1)+1, tmp, 4);
            Vector4 v2 = {tmp[0], tmp[1], tmp[2], tmp[3]};
            cgltf_accessor_read_float(output, 3*(key_frame+1), tmp, 4);
            Vector4 in_tangent_2 = {tmp[0], tmp[1], tmp[2], 0.0f};
            Vector4 *r = (Vector4 *)data;

            v1 = QuaternionNormalize(v1);
            v2 = QuaternionNormalize(v2);

            if (Vector4DotProduct(v1, v2) < 0.0f)
            {
                v2 = Vector4Negate(v2);
            }

            out_tangent_1 = Vector4Scale(out_tangent_1, duration);
            in_tangent_2 = Vector4Scale(in_tangent_2, duration);

            *r = QuaternionCubicHermiteSpline(v1, out_tangent_1, v2, in_tangent_2, t);
        } break;
        default: break;
        }
    }

    return true;
}

void build_pose_from_parent_joints(Bones bones, Transforms transforms)
{
    assert(bones.count <= transforms.count);
    for (size_t i = 0; i < bones.count; i++) {
        Bone bone = bones.items[i];
        if (bone.parent >= 0) {
            assert(i < INT_MAX && "bones count was higher than integer max");
            if (bone.parent > (int)i) {
                printf("WARNING: skipping bone, not topologically sorted: bone %zu has parent %d\n", i, bone.parent);
            }
            Transform *child = &transforms.items[i];
            Transform parent = transforms.items[bone.parent];

            child->rotation = QuaternionMultiply(parent.rotation, child->rotation);
            child->scale = Vector3Multiply(parent.scale, child->scale);
            child->translation = Vector3Multiply(child->translation, parent.scale);
            child->translation = Vector3RotateByQuaternion(child->translation, parent.rotation);
            child->translation = Vector3Add(child->translation, parent.translation);
        }
    }

}

typedef struct {
    cgltf_animation_channel *translate;
    cgltf_animation_channel *rotate;
    cgltf_animation_channel *scale;
} Channels;

#define GLTF_FRAMERATE 60.0f

Model_Animations load_model_animations_gltf(const char *file_path)
{
    Model_Animations animations = {0};
    String_Builder sb = {0};
    if (!read_entire_file(file_path, &sb)) return animations;

    cgltf_data *data = NULL;
    cgltf_options options = {0};
    cgltf_result res = cgltf_parse(&options, sb.items, sb.count, &data);
    if (res != cgltf_result_success) {
        printf("gltf error %s, for file %s\n", cgltf_res_to_str(res), file_path);
        goto end;
    }

    res = cgltf_load_buffers(&options, data, file_path);
    if (res != cgltf_result_success) {
        printf("gltf error %s, while loading buffers\n", cgltf_res_to_str(res));
        goto end;
    }

    if (data->skins_count > 0) {
        cgltf_skin skin = data->skins[0];
        size_t joint_count = skin.joints_count;
        Matrix *ext_offset = malloc(joint_count*sizeof(Matrix));
        for (size_t k = 0; k < joint_count; k++) {
            ext_offset[k] = MatrixIdentity();
            cgltf_node *n = skin.joints[k]->parent;
            while (n) {
                bool is_joint = false;
                for (size_t j = 0; j < joint_count; j++) {
                    if (skin.joints[j] == n) {
                        is_joint = true;
                        break;
                    }
                }

                if (is_joint) break;

                Matrix node_scale = MatrixScale(n->scale[0], n->scale[1], n->scale[2]);
                Matrix node_rotation = QuaternionToMatrix((Quaternion){n->rotation[0], n->rotation[1], n->rotation[2], n->rotation[3]});
                Matrix node_translation = MatrixTranslate(n->translation[0], n->translation[1], n->translation[2]);
                Matrix node_transform = MatrixMultiply(MatrixMultiply(node_scale, node_rotation), node_translation);

                ext_offset[k] = MatrixMultiply(ext_offset[k], node_transform);
                n = n->parent;
            }
        }

        Bones bones = load_gltf_bones(skin);
        for (size_t a = 0; a < data->animations_count; a++) {
            Model_Animation animation = {.bone_count = bones.count};
            cgltf_animation anim_data = data->animations[a];
            Channels *bone_channels = calloc(bones.count, sizeof(Channels));
            float anim_duration = 0.0f;
            for (size_t j = 0; j < anim_data.channels_count; j++) {
                cgltf_animation_channel channel = anim_data.channels[j];
                int bone_idx = -1;
                for (size_t k = 0; k < skin.joints_count; k++) {
                    if (anim_data.channels[j].target_node == skin.joints[k]) {
                        bone_idx = k;
                        break;
                    }
                }

                if (bone_idx == -1) continue;

                switch (channel.target_path) {
                case cgltf_animation_path_type_translation:
                    bone_channels[bone_idx].translate = &anim_data.channels[j];
                break;
                case cgltf_animation_path_type_rotation:
                    bone_channels[bone_idx].rotate = &anim_data.channels[j];
                break;
                case cgltf_animation_path_type_scale:
                    bone_channels[bone_idx].scale = &anim_data.channels[j];
                break;
                case cgltf_animation_path_type_weights:
                case cgltf_animation_path_type_invalid:
                case cgltf_animation_path_type_max_enum:
                default:
                    printf("ERROR: invalid channel target path %d\n", channel.target_path);
                    assert(0); // TODO: at some point switch to ASSERT macro
                }

                float time = 0.0f;
                cgltf_bool result = cgltf_accessor_read_float(channel.sampler->input, channel.sampler->input->count - 1, &time, 1);
                if (!result) {
                    printf("ERROR: failed to load input time\n");
                    continue;
                }

                anim_duration = (time > anim_duration) ? time : anim_duration;
            }

            if (anim_data.name) snprintf(animation.name, sizeof(animation.name), "%s", anim_data.name);

            size_t key_frame_count = anim_duration*GLTF_FRAMERATE + 1;
            for (size_t j = 0; j < key_frame_count; j++) {
                Key_Frame key_frame = {0};
                float time = j/GLTF_FRAMERATE;

                for (size_t k = 0; k < bones.count; k++) {
                    Vector3 translation = {skin.joints[k]->translation[0],
                                           skin.joints[k]->translation[1],
                                           skin.joints[k]->translation[2]};
                    Quaternion rotation = {skin.joints[k]->rotation[0],
                                           skin.joints[k]->rotation[1],
                                           skin.joints[k]->rotation[2],
                                           skin.joints[k]->rotation[3]};
                    Vector3 scale = {skin.joints[k]->scale[0], skin.joints[k]->scale[1], skin.joints[k]->scale[2]};

                    if (bone_channels[k].translate) {
                        if (!get_pose_at_time_gltf(bone_channels[k].translate->sampler->interpolation,
                                                   bone_channels[k].translate->sampler->input,
                                                   bone_channels[k].translate->sampler->output,
                                                   time,
                                                   &translation)) {
                            printf("ERROR: MODEL %s failed to load translate pose data for bone %s\n", file_path, bones.items[k].name);
                            assert(0);
                        }
                    }
                    if (bone_channels[k].rotate) {
                        if (!get_pose_at_time_gltf(bone_channels[k].rotate->sampler->interpolation,
                                                   bone_channels[k].rotate->sampler->input,
                                                   bone_channels[k].rotate->sampler->output,
                                                   time,
                                                   &rotation)) {
                            printf("ERROR: MODEL %s failed to load rotate pose data for bone %s\n", file_path, bones.items[k].name);
                            assert(0);
                        }
                    }
                    if (bone_channels[k].scale) {
                        if (!get_pose_at_time_gltf(bone_channels[k].scale->sampler->interpolation,
                                                   bone_channels[k].scale->sampler->input,
                                                   bone_channels[k].scale->sampler->output,
                                                   time,
                                                   &scale)) {
                            printf("ERROR: MODEL %s failed to load scale pose data for bone %s\n", file_path, bones.items[k].name);
                            assert(0);
                        }
                    }

                    Matrix S = MatrixScale(scale.x, scale.y, scale.z);
                    Matrix R = QuaternionToMatrix(rotation);
                    Matrix T = MatrixTranslate(translation.x, translation.y, translation.z);
                    Matrix joint_local = MatrixMultiply(MatrixMultiply(S, R), T);
                    Matrix combined = MatrixMultiply(joint_local, ext_offset[k]);
                    Transform t = {0};
                    MatrixDecompose(combined, &t.translation, &t.rotation, &t.scale);
                    da_append(&key_frame, t);
                }

                build_pose_from_parent_joints(bones, key_frame);
                da_append(&animation.key_frames, key_frame);
            }

            da_append(&animations, animation);
            free(bone_channels);
        }

        da_free(bones);
        free(ext_offset);
    }

end:
    sb_free(sb);
    cgltf_free(data);

    return animations;
}
