/**
 * @file tests/unit/platform/windows/test_projector_warp.cpp
 * @brief Render tests for the projector corner-pin pass on the WARP software adapter.
 */

// test includes
#include "../../../tests_common.h"

#ifdef _WIN32
  // standard includes
  #include <algorithm>
  #include <array>
  #include <cmath>
  #include <cstdint>
  #include <filesystem>
  #include <numbers>
  #include <string>
  #include <utility>
  #include <vector>

  // platform includes
  #include <d3d11.h>
  #include <d3dcompiler.h>
  #include <wrl/client.h>

  // local includes
  #include <src/platform/windows/projector_warp.h>

namespace {
  using Microsoft::WRL::ComPtr;

  constexpr UINT frame_width = 320;  ///< Rendered frame width.
  constexpr UINT frame_height = 180;  ///< Rendered frame height.

  /**
   * @brief Renders a gradient through the production shaders and reads the frame back.
   */
  class ProjectorWarpTest: public testing::TestWithParam<int> {
  protected:
    /**
     * @brief Create the software device, the pass, and the pipeline state its caller provides.
     */
    void SetUp() override {
      ASSERT_EQ(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, device.GetAddressOf(), nullptr, context.GetAddressOf()), S_OK);

      const auto vs = compile(L"projector_warp_vs.hlsl", "main_vs", "vs_5_0");
      const auto ps = compile(L"projector_warp_ps.hlsl", "main_ps", "ps_5_0");
      ASSERT_TRUE(vs && ps);
      ASSERT_EQ(pass.init(device.Get(), vs.Get(), ps.Get()), S_OK);

      D3D11_SAMPLER_DESC desc {};
      desc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
      desc.AddressU = desc.AddressV = desc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
      desc.ComparisonFunc = D3D11_COMPARISON_NEVER;
      desc.MaxLOD = D3D11_FLOAT32_MAX;
      ASSERT_EQ(device->CreateSamplerState(&desc, sampler.GetAddressOf()), S_OK);
      context->PSSetSamplers(0, 1, sampler.GetAddressOf());
      context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    }

    /**
     * @brief Compile a production shader.
     *
     * @param name Shader file name.
     * @param entrypoint Shader function.
     * @param model Shader model.
     * @return Compiled shader, or nullptr on failure.
     */
    static ComPtr<ID3DBlob> compile(const std::wstring &name, const char *entrypoint, const char *model) {
      const auto path = std::filesystem::path {SUNSHINE_SOURCE_DIR} / "src_assets/windows/assets/shaders/directx" / name;
      ComPtr<ID3DBlob> blob;
      ComPtr<ID3DBlob> messages;
      const auto status = D3DCompileFromFile(path.wstring().c_str(), nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE, entrypoint, model, D3DCOMPILE_ENABLE_STRICTNESS, 0, blob.GetAddressOf(), messages.GetAddressOf());
      EXPECT_EQ(status, S_OK) << (messages ? static_cast<const char *>(messages->GetBufferPointer()) : "no compiler output");
      return blob;
    }

    /**
     * @brief Create a captured picture whose red and green channels hold its upright position.
     *
     * @param width Texture width.
     * @param height Texture height.
     * @param rotation_steps Rotation from upright to texture coordinates.
     * @return Shader resource view of the picture.
     */
    ComPtr<ID3D11ShaderResourceView> make_gradient(UINT width, UINT height, int rotation_steps) const {
      const double angle = rotation_steps * std::numbers::pi / 2.0;
      const double cosine = std::round(std::cos(angle));
      const double sine = std::round(std::sin(angle));
      std::vector<std::uint8_t> pixels(std::size_t {4} * width * height);
      for (UINT y = 0; y < height; ++y) {
        for (UINT x = 0; x < width; ++x) {
          const double u = (x + 0.5) / width - 0.5;
          const double v = (y + 0.5) / height - 0.5;
          auto *pixel = &pixels[(std::size_t {y} * width + x) * 4];
          pixel[0] = 128;
          pixel[1] = static_cast<std::uint8_t>((-sine * u + cosine * v + 0.5) * 255.0);
          pixel[2] = static_cast<std::uint8_t>((cosine * u + sine * v + 0.5) * 255.0);
          pixel[3] = 255;
        }
      }

      D3D11_TEXTURE2D_DESC desc {};
      desc.Width = width;
      desc.Height = height;
      desc.MipLevels = 1;
      desc.ArraySize = 1;
      desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
      desc.SampleDesc.Count = 1;
      desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
      const D3D11_SUBRESOURCE_DATA data {pixels.data(), width * 4, 0};
      ComPtr<ID3D11Texture2D> texture;
      EXPECT_EQ(device->CreateTexture2D(&desc, &data, texture.GetAddressOf()), S_OK);
      ComPtr<ID3D11ShaderResourceView> view;
      EXPECT_EQ(device->CreateShaderResourceView(texture.Get(), nullptr, view.GetAddressOf()), S_OK);
      return view;
    }

    /**
     * @brief Read the rendered frame.
     *
     * @return BGRA pixels without row padding.
     */
    std::vector<std::uint8_t> read_frame() const {
      ComPtr<ID3D11Resource> frame;
      pass.output()->GetResource(frame.GetAddressOf());

      D3D11_TEXTURE2D_DESC desc {};
      desc.Width = frame_width;
      desc.Height = frame_height;
      desc.MipLevels = 1;
      desc.ArraySize = 1;
      desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
      desc.SampleDesc.Count = 1;
      desc.Usage = D3D11_USAGE_STAGING;
      desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
      ComPtr<ID3D11Texture2D> staging;
      EXPECT_EQ(device->CreateTexture2D(&desc, nullptr, staging.GetAddressOf()), S_OK);
      context->CopyResource(staging.Get(), frame.Get());

      std::vector<std::uint8_t> pixels(std::size_t {4} * frame_width * frame_height);
      D3D11_MAPPED_SUBRESOURCE mapped {};
      EXPECT_EQ(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped), S_OK);
      for (UINT y = 0; y < frame_height; ++y) {
        std::copy_n(static_cast<const std::uint8_t *>(mapped.pData) + std::size_t {y} * mapped.RowPitch, std::size_t {4} * frame_width, &pixels[std::size_t {4} * frame_width * y]);
      }
      context->Unmap(staging.Get(), 0);
      return pixels;
    }

    ComPtr<ID3D11Device> device;  ///< Software device.
    ComPtr<ID3D11DeviceContext> context;  ///< Immediate context.
    ComPtr<ID3D11SamplerState> sampler;  ///< Linear sampler.
    platf::dxgi::projector_warp_pass_t pass;  ///< Pass under test.
  };

  /**
   * @brief Position of a pixel relative to the picture edges.
   */
  enum class region_e {
    inside,  ///< Well inside the picture.
    outside,  ///< Well outside the picture.
    edge,  ///< Close enough to an edge to be blended.
  };

  /**
   * @brief Find where a frame pixel falls in the picture.
   *
   * @param warp Picture placement.
   * @param x Horizontal pixel.
   * @param y Vertical pixel.
   * @return Region and unclamped picture position.
   */
  std::pair<region_e, projector::point_t> locate(const projector::warp_t &warp, UINT x, UINT y) {
    const double u = (x + 0.5) / frame_width;
    const double v = (y + 0.5) / frame_height;
    const auto &m = warp.frame_to_picture;
    const double w = m[6] * u + m[7] * v + m[8];
    const projector::point_t point {(m[0] * u + m[1] * v + m[2]) / w, (m[3] * u + m[4] * v + m[5]) / w};
    const double distance = std::min({point.x, point.y, 1.0 - point.x, 1.0 - point.y});
    if (w <= 0.0 || distance < -0.02) {
      return {region_e::outside, point};
    }
    return {distance > 0.02 ? region_e::inside : region_e::edge, point};
  }

  constexpr projector::corners_t test_corners {100, 150, -50, 50, -120, -80, 60, -30};  ///< Four different corner moves.
}  // namespace

/**
 * @brief Verify every pixel shows the expected picture position for each display rotation, over a black frame.
 */
TEST_P(ProjectorWarpTest, PlacesTheUprightPictureBetweenItsCorners) {
  const auto warp = projector::make_warp({0.0, 0.0, 1.0, 1.0}, test_corners);
  ASSERT_TRUE(warp);
  const bool portrait = GetParam() % 2 != 0;
  const auto input = make_gradient(portrait ? 360 : 640, portrait ? 640 : 360, GetParam());
  ASSERT_EQ(pass.draw(device.Get(), context.Get(), input.Get(), DXGI_FORMAT_B8G8R8A8_UNORM, frame_width, frame_height, *warp, GetParam(), {}), S_OK);

  const auto pixels = read_frame();
  std::size_t inside = 0;
  std::size_t outside = 0;
  std::size_t wrong = 0;
  for (UINT y = 0; y < frame_height; ++y) {
    for (UINT x = 0; x < frame_width; ++x) {
      const auto *pixel = &pixels[(std::size_t {y} * frame_width + x) * 4];
      const auto [region, point] = locate(*warp, x, y);
      if (region == region_e::inside) {
        ++inside;
        wrong += std::abs(pixel[2] - point.x * 255.0) > 3.0 || std::abs(pixel[1] - point.y * 255.0) > 3.0;
      } else if (region == region_e::outside) {
        ++outside;
        wrong += pixel[0] != 0 || pixel[1] != 0 || pixel[2] != 0;
      }
    }
  }
  EXPECT_GT(inside, 20000U);
  EXPECT_GT(outside, 8000U);
  EXPECT_EQ(wrong, 0U);
}

INSTANTIATE_TEST_SUITE_P(Rotations, ProjectorWarpTest, testing::Values(0, -1, -2, -3));

/**
 * @brief Verify brightness changes the picture but leaves the surrounding frame black.
 */
TEST_F(ProjectorWarpTest, KeepsTheSurroundingsBlackWhenBrightening) {
  const auto warp = projector::make_warp({0.0, 0.0, 1.0, 1.0}, test_corners);
  ASSERT_TRUE(warp);
  const auto input = make_gradient(640, 360, 0);
  platf::dxgi::projector_warp_pass_t::color_t color;
  color.brightness = 0.2f;
  color.adjusted = true;
  ASSERT_EQ(pass.draw(device.Get(), context.Get(), input.Get(), DXGI_FORMAT_B8G8R8A8_UNORM, frame_width, frame_height, *warp, 0, color), S_OK);

  const auto pixels = read_frame();
  std::size_t wrong = 0;
  for (UINT y = 0; y < frame_height; ++y) {
    for (UINT x = 0; x < frame_width; ++x) {
      const auto *pixel = &pixels[(std::size_t {y} * frame_width + x) * 4];
      const auto [region, point] = locate(*warp, x, y);
      if (region == region_e::inside) {
        wrong += std::abs(pixel[2] - std::min(255.0, point.x * 255.0 + 51.0)) > 4.0;
      } else if (region == region_e::outside) {
        wrong += pixel[0] != 0 || pixel[1] != 0 || pixel[2] != 0;
      }
    }
  }
  EXPECT_EQ(wrong, 0U);
}
#endif
