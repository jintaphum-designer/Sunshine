/**
 * Projector corner geometry. Mirrors src/projector.h so the preview matches the stream.
 *
 * Corner order is top-left, top-right, bottom-right, bottom-left. Positions are fractions of the frame.
 */

/** Configuration keys of the corner offsets, in x/y pairs following the corner order. */
export const CORNER_KEYS = ['tl', 'tr', 'br', 'bl'].flatMap(corner => [`projector_corner_${corner}_x`, `projector_corner_${corner}_y`])

/** Smallest accepted corner cross product, in units of frame area. */
const MIN_CORNER_AREA = 1e-3

const clamp = (value, min, max) => Math.min(max, Math.max(min, value))

/**
 * Corners of the picture before any of them is moved.
 *
 * @param {{left: number, right: number, top: number, bottom: number}} margins Margins in percent.
 * @returns {{x: number, y: number}[]} Corner positions.
 */
export function pictureCorners({ left, right, top, bottom }) {
  const availableWidth = Math.max(1, 100 - left - right)
  const availableHeight = Math.max(1, 100 - top - bottom)
  // The picture and the frame share the same aspect ratio in the preview
  const size = Math.min(availableWidth, availableHeight)
  const x0 = (left + (availableWidth - size) / 2) / 100
  const y0 = (top + (availableHeight - size) / 2) / 100
  const x1 = x0 + size / 100
  const y1 = y0 + size / 100
  return [{ x: x0, y: y0 }, { x: x1, y: y0 }, { x: x1, y: y1 }, { x: x0, y: y1 }]
}

/**
 * Apply corner offsets in tenths of a percent.
 *
 * @param {{x: number, y: number}[]} base Corners before moving them.
 * @param {number[]} offsets Eight offsets as x/y pairs.
 * @returns {{x: number, y: number}[]} Moved corners, kept inside the frame.
 */
export function moveCorners(base, offsets) {
  return base.map((corner, i) => ({
    x: clamp(corner.x + offsets[i * 2] / 1000, 0, 1),
    y: clamp(corner.y + offsets[i * 2 + 1] / 1000, 0, 1),
  }))
}

/**
 * Whether the corners form a convex shape that can hold the picture.
 *
 * @param {{x: number, y: number}[]} quad Corner positions.
 * @returns {boolean} `true` when the shape can be used.
 */
export function isUsableQuad(quad) {
  return quad.every((a, i) => {
    const b = quad[(i + 1) % 4]
    const c = quad[(i + 2) % 4]
    return (b.x - a.x) * (c.y - b.y) - (b.y - a.y) * (c.x - b.x) >= MIN_CORNER_AREA
  })
}

/**
 * Build the perspective mapping from picture to frame positions.
 *
 * @param {{x: number, y: number}[]} quad Corner positions.
 * @returns {(u: number, v: number) => {x: number, y: number}} Mapping function.
 */
export function perspective([p0, p1, p2, p3]) {
  const dx1 = p1.x - p2.x
  const dx2 = p3.x - p2.x
  const dx3 = p0.x - p1.x + p2.x - p3.x
  const dy1 = p1.y - p2.y
  const dy2 = p3.y - p2.y
  const dy3 = p0.y - p1.y + p2.y - p3.y
  const det = dx1 * dy2 - dx2 * dy1
  const g = (dx3 * dy2 - dx2 * dy3) / det
  const h = (dx1 * dy3 - dx3 * dy1) / det
  return (u, v) => {
    const w = g * u + h * v + 1
    return {
      x: ((p1.x - p0.x + g * p1.x) * u + (p3.x - p0.x + h * p3.x) * v + p0.x) / w,
      y: ((p1.y - p0.y + g * p1.y) * u + (p3.y - p0.y + h * p3.y) * v + p0.y) / w,
    }
  }
}
