/**
 * @file src/projector.h
 * @brief Projector corner-pin geometry shared by the encoder, input mapping, and tests.
 */
#pragma once

// standard includes
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>

/**
 * @brief Pure geometry helpers for free corner placement of the streamed picture.
 */
namespace projector {
  /**
   * @brief Corner offsets in tenths of a percent of the frame, as x/y pairs.
   *
   * Order: top-left, top-right, bottom-right, bottom-left. Offsets are relative to the picture placed by the margins.
   */
  using corners_t = std::array<int, 8>;

  /**
   * @brief Point in normalized coordinates, where (0, 0) is the top-left and (1, 1) the bottom-right.
   */
  struct point_t {
    double x;  ///< Horizontal position.
    double y;  ///< Vertical position.
  };

  /**
   * @brief Rectangle in normalized frame coordinates.
   */
  struct rect_t {
    double left;  ///< Left edge.
    double top;  ///< Top edge.
    double width;  ///< Width.
    double height;  ///< Height.
  };

  /**
   * @brief Perspective mapping between the encoded frame and the captured picture.
   */
  struct warp_t {
    std::array<point_t, 4> quad;  ///< Picture corners in the frame: top-left, top-right, bottom-right, bottom-left.
    std::array<double, 9> frame_to_picture;  ///< Row-major homography from frame to picture coordinates.
  };

  /**
   * @brief Smallest accepted corner cross product, in units of frame area.
   */
  constexpr double min_corner_area = 1e-3;

  /**
   * @brief Whether a quad is convex, correctly ordered, and large enough for a stable perspective mapping.
   *
   * @param quad Corners in top-left, top-right, bottom-right, bottom-left order.
   * @return `true` when the quad can be used.
   */
  inline bool is_usable_quad(const std::array<point_t, 4> &quad) {
    for (std::size_t i = 0; i < 4; ++i) {
      const auto &a = quad[i];
      const auto &b = quad[(i + 1) % 4];
      const auto &c = quad[(i + 2) % 4];
      if ((b.x - a.x) * (c.y - b.y) - (b.y - a.y) * (c.x - b.x) < min_corner_area) {
        return false;
      }
    }
    return true;
  }

  /**
   * @brief Build the perspective mapping for the configured corner offsets.
   *
   * @param picture Picture rectangle before moving its corners.
   * @param corners Corner offsets.
   * @return Mapping, or std::nullopt when no corner is moved or the corners do not form a usable quad.
   */
  inline std::optional<warp_t> make_warp(const rect_t &picture, const corners_t &corners) {
    if (std::all_of(corners.begin(), corners.end(), [](int value) {
          return value == 0;
        })) {
      return std::nullopt;
    }

    warp_t warp {};
    for (std::size_t i = 0; i < 4; ++i) {
      const double base_x = picture.left + ((i == 1 || i == 2) ? picture.width : 0.0);
      const double base_y = picture.top + (i >= 2 ? picture.height : 0.0);
      warp.quad[i] = {
        std::clamp(base_x + corners[i * 2] / 1000.0, 0.0, 1.0),
        std::clamp(base_y + corners[i * 2 + 1] / 1000.0, 0.0, 1.0),
      };
    }
    if (!is_usable_quad(warp.quad)) {
      return std::nullopt;
    }

    // Homography from the unit square to the quad
    const auto &[p0, p1, p2, p3] = warp.quad;
    const double dx1 = p1.x - p2.x;
    const double dx2 = p3.x - p2.x;
    const double dx3 = p0.x - p1.x + p2.x - p3.x;
    const double dy1 = p1.y - p2.y;
    const double dy2 = p3.y - p2.y;
    const double dy3 = p0.y - p1.y + p2.y - p3.y;
    const double det = dx1 * dy2 - dx2 * dy1;
    const double g = (dx3 * dy2 - dx2 * dy3) / det;
    const double h = (dx1 * dy3 - dx3 * dy1) / det;
    const double a = p1.x - p0.x + g * p1.x;
    const double b = p3.x - p0.x + h * p3.x;
    const double c = p0.x;
    const double d = p1.y - p0.y + g * p1.y;
    const double e = p3.y - p0.y + h * p3.y;
    const double f = p0.y;

    // Its adjugate is the inverse up to scale, which perspective division cancels out
    auto &m = warp.frame_to_picture;
    m = {
      e - f * h,
      c * h - b,
      b * f - c * e,
      f * g - d,
      a - c * g,
      c * d - a * f,
      d * h - e * g,
      b * g - a * h,
      a * e - b * d,
    };

    // Keep the perspective divisor positive inside the picture so shaders can reject points behind the horizon
    const double center_x = (p0.x + p1.x + p2.x + p3.x) / 4.0;
    const double center_y = (p0.y + p1.y + p2.y + p3.y) / 4.0;
    const double divisor = m[6] * center_x + m[7] * center_y + m[8];
    for (auto &value : m) {
      value /= divisor;
    }
    return warp;
  }

  /**
   * @brief Map a frame position to a picture position.
   *
   * @param warp Perspective mapping.
   * @param point Position in the frame.
   * @return Position in the picture, clamped to its edges.
   */
  inline point_t to_picture(const warp_t &warp, const point_t &point) {
    const auto &m = warp.frame_to_picture;
    const double divisor = std::max(1e-6, m[6] * point.x + m[7] * point.y + m[8]);
    return {
      std::clamp((m[0] * point.x + m[1] * point.y + m[2]) / divisor, 0.0, 1.0),
      std::clamp((m[3] * point.x + m[4] * point.y + m[5]) / divisor, 0.0, 1.0),
    };
  }
}  // namespace projector
