#pragma once

// An example of your own shader drawing at a moment: a ring painted on the ground. It follows slopes and steps, and
// never paints a character. See ground_circle.hlsl and docs/your_own_shaders.md.
//
// Compile its shaders at build time, never at load. These commands write the headers this file includes:
//
//   fxc /T vs_4_0 /E vsWholeTarget /Vn GROUND_CIRCLE_VS /Fh shaders/ground_circle_vs.h ground_circle.hlsl
//   fxc /T ps_4_0 /E psMain /Vn GROUND_CIRCLE_PS /Fh shaders/ground_circle_ps.h ground_circle.hlsl

#include <d3d11.h>

#include <cmath>
#include <cstring>

#include "good_render.h"

#include "shaders/ground_circle_ps.h"
#include "shaders/ground_circle_vs.h"

namespace good_render_example {

class GroundCircle {
public:
    // Call it at your first moment, with the game's device (`moment->context`'s). Returns false if it could not create
    // any part.
    bool create(ID3D11Device* device) {
        D3D11_BUFFER_DESC constants{};
        constants.ByteWidth = sizeof(Constants);
        constants.Usage = D3D11_USAGE_DYNAMIC;
        constants.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        constants.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

        // Blends by alpha over the bound target. Leaves the target's alpha unchanged.
        D3D11_BLEND_DESC blend{};
        blend.RenderTarget[0].BlendEnable = TRUE;
        blend.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
        blend.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        blend.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        blend.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO;
        blend.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
        blend.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        blend.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN |
                                                      D3D11_COLOR_WRITE_ENABLE_BLUE;

        // No test against the game's depth buffer. The shader reads the scene's depth.
        D3D11_DEPTH_STENCIL_DESC depth{};
        depth.DepthEnable = FALSE;
        depth.StencilEnable = FALSE;

        D3D11_RASTERIZER_DESC raster{};
        raster.FillMode = D3D11_FILL_SOLID;
        raster.CullMode = D3D11_CULL_NONE;
        raster.DepthClipEnable = TRUE;

        return SUCCEEDED(device->CreateVertexShader(GROUND_CIRCLE_VS, sizeof(GROUND_CIRCLE_VS), nullptr,
                                                    &vertex_shader)) &&
               SUCCEEDED(device->CreatePixelShader(GROUND_CIRCLE_PS, sizeof(GROUND_CIRCLE_PS), nullptr,
                                                   &pixel_shader)) &&
               SUCCEEDED(device->CreateBuffer(&constants, nullptr, &constant_buffer)) &&
               SUCCEEDED(device->CreateBlendState(&blend, &blend_state)) &&
               SUCCEEDED(device->CreateDepthStencilState(&depth, &depth_state)) &&
               SUCCEEDED(device->CreateRasterizerState(&raster, &raster_state));
    }

    // Call it after you unsubscribe, or before you ever subscribed.
    void release() {
        for (IUnknown** made : {(IUnknown**)&vertex_shader, (IUnknown**)&pixel_shader, (IUnknown**)&constant_buffer,
                                (IUnknown**)&blend_state, (IUnknown**)&depth_state, (IUnknown**)&raster_state}) {
            if (*made != nullptr) {
                (*made)->Release();
                *made = nullptr;
            }
        }
    }

    // Draws a ring of `radius` around `centre`, `thickness` across, in `rgba`. Distances are in MumbleLink's metres.
    // Call it from your callback at a world moment, up to MOMENT_WORLD_FINISHED. At MOMENT_AFTER_DECALS it goes over
    // the game's telegraphs and under water and effects. It draws nothing without a camera or the scene's depth, nor
    // before create() has succeeded (raster_state is the last it makes): an addon loaded mid-frame sees that frame's
    // moments first.
    void draw(const good_render::Moment& moment, const float centre[3], float radius, float thickness,
              const float rgba[4]) {
        const good_render::Camera* camera = moment.camera;
        if (raster_state == nullptr || camera == nullptr || moment.linear_depth == nullptr ||
            moment.moment > good_render::MOMENT_WORLD_FINISHED) {
            return;
        }
        ID3D11DeviceContext* context = moment.context;

        // The camera's axes, as its view matrix has them. Right is up crossed with front.
        Constants values{};
        const float* front = camera->front;
        const float* up = camera->up;
        const float right[3]{up[1] * front[2] - up[2] * front[1], up[2] * front[0] - up[0] * front[2],
                             up[0] * front[1] - up[1] * front[0]};
        const float right_length = std::sqrt(right[0] * right[0] + right[1] * right[1] + right[2] * right[2]);
        for (int axis = 0; axis < 3; ++axis) {
            values.camera_right[axis] = right[axis] / right_length;
            values.camera_up[axis] = up[axis];
            values.camera_front[axis] = front[axis];
            values.camera_from_centre[axis] = camera->position[axis] - centre[axis];
        }
        values.tan_half_height = std::tan(camera->fov * 0.5f);
        values.tan_half_width = values.tan_half_height * camera->aspect;
        values.z_far = moment.z_far;
        values.radius = radius;
        std::memcpy(values.colour, rgba, sizeof(values.colour));
        values.target_size[0] = (float)moment.width;
        values.target_size[1] = (float)moment.height;
        values.thickness = thickness;
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(context->Map(constant_buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
            return;
        }
        std::memcpy(mapped.pData, &values, sizeof(values));
        context->Unmap(constant_buffer, 0);

        // Everything below changes the game's state. restore() sets it back after the draw.
        SavedState saved;
        saved.capture(context);

        // No vertices. The vertex shader makes its triangle from SV_VertexID.
        context->IASetInputLayout(nullptr);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(vertex_shader, nullptr, 0);
        context->PSSetShader(pixel_shader, nullptr, 0);
        context->PSSetConstantBuffers(0, 1, &constant_buffer);
        ID3D11ShaderResourceView* scene[2]{moment.linear_depth, moment.mask};
        context->PSSetShaderResources(0, 2, scene);
        context->OMSetBlendState(blend_state, nullptr, 0xFFFFFFFF);
        context->OMSetDepthStencilState(depth_state, 0);
        context->RSSetState(raster_state);
        const D3D11_VIEWPORT viewport{0.f, 0.f, (float)moment.width, (float)moment.height, 0.f, 1.f};
        context->RSSetViewports(1, &viewport);

        context->Draw(3, 0);

        saved.restore(context);
    }

private:
    // ground_circle.hlsl's cbuffer.
    struct Constants {
        float camera_right[3];
        float tan_half_width;
        float camera_up[3];
        float tan_half_height;
        float camera_front[3];
        float z_far;
        float camera_from_centre[3];
        float radius;
        float colour[4];
        float target_size[2];
        float thickness;
        float padding;
    };

    // What draw() changes on the game's context. capture() reads it before the draw. restore() sets it back after.
    // Each Get adds a reference. restore() releases it after setting the object back.
    struct SavedState {
        ID3D11InputLayout* input_layout = nullptr;
        D3D11_PRIMITIVE_TOPOLOGY topology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
        ID3D11VertexShader* vertex_shader = nullptr;
        ID3D11PixelShader* pixel_shader = nullptr;
        ID3D11Buffer* ps_constants = nullptr;
        ID3D11ShaderResourceView* ps_resources[2]{};
        ID3D11BlendState* blend = nullptr;
        float blend_factor[4]{};
        UINT sample_mask = 0;
        ID3D11DepthStencilState* depth = nullptr;
        UINT stencil_ref = 0;
        ID3D11RasterizerState* raster = nullptr;
        D3D11_VIEWPORT viewports[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
        UINT viewport_count = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;

        void capture(ID3D11DeviceContext* context) {
            context->IAGetInputLayout(&input_layout);
            context->IAGetPrimitiveTopology(&topology);
            context->VSGetShader(&vertex_shader, nullptr, nullptr);
            context->PSGetShader(&pixel_shader, nullptr, nullptr);
            context->PSGetConstantBuffers(0, 1, &ps_constants);
            context->PSGetShaderResources(0, 2, ps_resources);
            context->OMGetBlendState(&blend, blend_factor, &sample_mask);
            context->OMGetDepthStencilState(&depth, &stencil_ref);
            context->RSGetState(&raster);
            context->RSGetViewports(&viewport_count, viewports);
        }

        void restore(ID3D11DeviceContext* context) {
            context->IASetInputLayout(input_layout);
            context->IASetPrimitiveTopology(topology);
            context->VSSetShader(vertex_shader, nullptr, 0);
            context->PSSetShader(pixel_shader, nullptr, 0);
            context->PSSetConstantBuffers(0, 1, &ps_constants);
            context->PSSetShaderResources(0, 2, ps_resources);
            context->OMSetBlendState(blend, blend_factor, sample_mask);
            context->OMSetDepthStencilState(depth, stencil_ref);
            context->RSSetState(raster);
            context->RSSetViewports(viewport_count, viewports);
            for (IUnknown* held : {(IUnknown*)input_layout, (IUnknown*)vertex_shader, (IUnknown*)pixel_shader,
                                   (IUnknown*)ps_constants, (IUnknown*)ps_resources[0], (IUnknown*)ps_resources[1],
                                   (IUnknown*)blend, (IUnknown*)depth, (IUnknown*)raster}) {
                if (held != nullptr) {
                    held->Release();
                }
            }
        }
    };

    ID3D11VertexShader* vertex_shader = nullptr;
    ID3D11PixelShader* pixel_shader = nullptr;
    ID3D11Buffer* constant_buffer = nullptr;
    ID3D11BlendState* blend_state = nullptr;
    ID3D11DepthStencilState* depth_state = nullptr;
    ID3D11RasterizerState* raster_state = nullptr;
};

} // namespace good_render_example
