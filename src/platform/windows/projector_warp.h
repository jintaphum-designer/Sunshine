/**
 * @file src/platform/windows/projector_warp.h
 * @brief D3D11 pass that draws the captured picture into a freely placed quad.
 */
#pragma once

// standard includes
#include <array>
#include <cmath>
#include <numbers>

// platform includes
#include <d3d11.h>
#include <wrl/client.h>

// local includes
#include "src/projector.h"

namespace platf::dxgi {
  /**
   * @brief Renders the captured picture, corner-pinned and color adjusted, into a frame-sized RGB texture.
   */
  class projector_warp_pass_t {
  public:
    /**
     * @brief Color adjustment applied to the picture but not to the black area around it.
     */
    struct color_t {
      std::array<float, 3> luma_weights {0.2126f, 0.7152f, 0.0722f};  ///< RGB luma weights.
      float contrast = 1.0f;  ///< Contrast around mid gray.
      float saturation = 1.0f;  ///< Color saturation.
      float brightness = 0.0f;  ///< Offset added to the RGB channels.
      bool adjusted = false;  ///< Whether any adjustment is applied.
    };

    /**
     * @brief Create the shaders of the pass.
     *
     * @param device D3D11 device that renders the pass.
     * @param vs Compiled vertex shader.
     * @param ps Compiled pixel shader.
     * @return D3D status.
     */
    HRESULT init(ID3D11Device *device, ID3DBlob *vs, ID3DBlob *ps) {
      const auto status = device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, vertex_shader.ReleaseAndGetAddressOf());
      if (FAILED(status)) {
        return status;
      }
      return device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, pixel_shader.ReleaseAndGetAddressOf());
    }

    /**
     * @brief Draw a picture. The caller provides the sampler, blend state and primitive topology.
     *
     * @param device D3D11 device that owns the resources.
     * @param context Immediate device context.
     * @param input Captured picture.
     * @param format Pixel format of the captured picture, also used for the output.
     * @param width Frame width.
     * @param height Frame height.
     * @param warp Picture placement.
     * @param rotation_steps Number of 90 degree steps from upright to captured texture coordinates.
     * @param color Color adjustment.
     * @return D3D status. On success, `output()` holds the frame.
     */
    HRESULT draw(ID3D11Device *device, ID3D11DeviceContext *context, ID3D11ShaderResourceView *input, DXGI_FORMAT format, UINT width, UINT height, const projector::warp_t &warp, int rotation_steps, const color_t &color) {
      if (const auto status = ensure_target(device, format, width, height); FAILED(status)) {
        return status;
      }

      const auto &m = warp.frame_to_picture;
      const auto angle = rotation_steps * std::numbers::pi / 2.0;
      const auto cosine = static_cast<float>(std::round(std::cos(angle)));
      const auto sine = static_cast<float>(std::round(std::sin(angle)));
      const std::array<float, 24> constants {
        // Homography rows
        static_cast<float>(m[0]),
        static_cast<float>(m[1]),
        static_cast<float>(m[2]),
        0.0f,
        static_cast<float>(m[3]),
        static_cast<float>(m[4]),
        static_cast<float>(m[5]),
        0.0f,
        static_cast<float>(m[6]),
        static_cast<float>(m[7]),
        static_cast<float>(m[8]),
        0.0f,
        // Rotation
        cosine,
        -sine,
        sine,
        cosine,
        // Color
        color.luma_weights[0],
        color.luma_weights[1],
        color.luma_weights[2],
        format == DXGI_FORMAT_R16G16B16A16_FLOAT ? 1.0f : 0.0f,
        color.contrast,
        color.saturation,
        color.brightness,
        color.adjusted ? 1.0f : 0.0f,
      };
      if (const auto status = update_constants(device, context, constants); FAILED(status)) {
        return status;
      }

      const D3D11_VIEWPORT viewport {0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height), 0.0f, 1.0f};
      context->OMSetRenderTargets(1, target_view.GetAddressOf(), nullptr);
      context->RSSetViewports(1, &viewport);
      context->VSSetShader(vertex_shader.Get(), nullptr, 0);
      context->PSSetShader(pixel_shader.Get(), nullptr, 0);
      context->PSSetConstantBuffers(4, 1, constant_buffer.GetAddressOf());
      context->PSSetShaderResources(0, 1, &input);
      context->Draw(3, 0);

      // The target is sampled next, which requires unbinding it as an output
      context->OMSetRenderTargets(0, nullptr, nullptr);
      return S_OK;
    }

    /**
     * @brief Get the frame drawn last.
     *
     * @return Shader resource view of the frame, or nullptr before the first draw.
     */
    [[nodiscard]] ID3D11ShaderResourceView *output() const {
      return target_resource.Get();
    }

  private:
    /**
     * @brief Create the output texture when the frame size or pixel format changes.
     *
     * @param device D3D11 device that owns the texture.
     * @param format Pixel format.
     * @param width Frame width.
     * @param height Frame height.
     * @return D3D status.
     */
    HRESULT ensure_target(ID3D11Device *device, DXGI_FORMAT format, UINT width, UINT height) {
      if (target_view && target_format == format && target_width == width && target_height == height) {
        return S_OK;
      }
      target_view.Reset();
      target_resource.Reset();

      D3D11_TEXTURE2D_DESC desc {};
      desc.Width = width;
      desc.Height = height;
      desc.MipLevels = 1;
      desc.ArraySize = 1;
      desc.Format = format;
      desc.SampleDesc.Count = 1;
      desc.Usage = D3D11_USAGE_DEFAULT;
      desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

      Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
      auto status = device->CreateTexture2D(&desc, nullptr, texture.GetAddressOf());
      if (FAILED(status)) {
        return status;
      }
      status = device->CreateShaderResourceView(texture.Get(), nullptr, target_resource.GetAddressOf());
      if (FAILED(status)) {
        return status;
      }
      status = device->CreateRenderTargetView(texture.Get(), nullptr, target_view.GetAddressOf());
      if (FAILED(status)) {
        return status;
      }
      target_format = format;
      target_width = width;
      target_height = height;
      return S_OK;
    }

    /**
     * @brief Upload the shader constants when they change.
     *
     * @param device D3D11 device that owns the buffer.
     * @param context Immediate device context.
     * @param constants New constants.
     * @return D3D status.
     */
    HRESULT update_constants(ID3D11Device *device, ID3D11DeviceContext *context, const std::array<float, 24> &constants) {
      if (!constant_buffer) {
        D3D11_BUFFER_DESC desc {};
        desc.ByteWidth = sizeof(constants);
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        const auto status = device->CreateBuffer(&desc, nullptr, constant_buffer.GetAddressOf());
        if (FAILED(status)) {
          return status;
        }
      } else if (constants == uploaded_constants) {
        return S_OK;
      }
      context->UpdateSubresource(constant_buffer.Get(), 0, nullptr, constants.data(), 0, 0);
      uploaded_constants = constants;
      return S_OK;
    }

    Microsoft::WRL::ComPtr<ID3D11VertexShader> vertex_shader;  ///< Full-screen triangle shader.
    Microsoft::WRL::ComPtr<ID3D11PixelShader> pixel_shader;  ///< Perspective sampling shader.
    Microsoft::WRL::ComPtr<ID3D11Buffer> constant_buffer;  ///< Shader constants.
    std::array<float, 24> uploaded_constants {};  ///< Constants currently in the buffer.
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> target_view;  ///< Output render target.
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> target_resource;  ///< Output shader resource.
    DXGI_FORMAT target_format = DXGI_FORMAT_UNKNOWN;  ///< Output pixel format.
    UINT target_width = 0;  ///< Output width.
    UINT target_height = 0;  ///< Output height.
  };
}  // namespace platf::dxgi
