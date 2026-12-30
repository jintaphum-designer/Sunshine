import { mount } from '@vue/test-utils'
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest'
import ProjectorSettings from '../../src_assets/common/assets/web/configs/tabs/audiovideo/ProjectorSettings.vue'
import configTabs from '../../src_assets/common/assets/web/configs/config_tabs.json'

function mountProjector(overrides = {}) {
  const config = { ...configTabs.find(tab => tab.id === 'av').options, ...overrides }
  const wrapper = mount(ProjectorSettings, {
    props: { platform: 'windows', config },
    global: { mocks: { $t: key => key } },
  })
  return { wrapper, config }
}

describe('projector settings', () => {
  beforeEach(() => {
    vi.useFakeTimers()
    globalThis.fetch = vi.fn(async () => new Response('{"status":true}', { status: 200 }))
  })

  afterEach(() => {
    vi.useRealTimers()
    delete globalThis.fetch
  })

  it('sends changes to the running stream', async () => {
    const { wrapper } = mountProjector()
    await wrapper.get('#projector_margin_top').setValue(15)
    await vi.advanceTimersByTimeAsync(200)
    expect(globalThis.fetch).toHaveBeenCalledTimes(1)
    const [url, options] = globalThis.fetch.mock.calls[0]
    expect(url).toBe('./api/projector')
    expect(JSON.parse(options.body).projector_margin_top).toBe(15)
  })

  it('does not send changes when live update is off', async () => {
    const { wrapper } = mountProjector()
    await wrapper.get('#projector_live').setValue(false)
    await wrapper.get('#projector_margin_top').setValue(15)
    await vi.advanceTimersByTimeAsync(200)
    expect(globalThis.fetch).not.toHaveBeenCalled()
  })

  const outline = wrapper => wrapper.get('.projector-picture polygon').attributes('points')

  // jsdom has no layout, so give the drawing a size that maps one pixel to 0.1%
  const drag = async (wrapper, target, from, to) => {
    wrapper.get('.projector-frame').element.getBoundingClientRect = () => ({ left: 0, top: 0, width: 1000, height: 1000 })
    const event = (type, [clientX, clientY]) => Object.assign(new Event(type, { bubbles: true, cancelable: true }), { clientX, clientY, pointerId: 1 })
    wrapper.get('.projector-frame').element.setPointerCapture = vi.fn()
    wrapper.get(target).element.dispatchEvent(event('pointerdown', from))
    wrapper.get('.projector-frame').element.dispatchEvent(event('pointermove', to))
    wrapper.get('.projector-frame').element.dispatchEvent(event('pointerup', to))
    await wrapper.vm.$nextTick()
  }

  it('fills the frame by default', () => {
    const { wrapper } = mountProjector()
    expect(outline(wrapper)).toBe('0.0,0.0 1600.0,0.0 1600.0,900.0 0.0,900.0')
  })

  it('shrinks the picture to fit inside the margins', () => {
    const { wrapper } = mountProjector({ projector_margin_top: 20, projector_margin_bottom: 10 })
    expect(outline(wrapper)).toBe('240.0,180.0 1360.0,180.0 1360.0,810.0 240.0,810.0')
  })

  it('moves a single corner by dragging it', async () => {
    const { wrapper, config } = mountProjector()
    await drag(wrapper, '#projector_handle_tl', [0, 0], [120, 80])
    expect(config.projector_corner_tl_x).toBe(120)
    expect(config.projector_corner_tl_y).toBe(80)
    expect(config.projector_corner_tr_x).toBe(0)
    expect(Object.is(config.projector_corner_br_x, 0)).toBe(true)
    expect(outline(wrapper)).toBe('192.0,72.0 1600.0,0.0 1600.0,900.0 0.0,900.0')
  })

  it('moves the whole picture and stops at the frame edge', async () => {
    const { wrapper, config } = mountProjector({ projector_margin_right: 20 })
    await drag(wrapper, '.projector-picture', [400, 500], [900, 500])
    expect(['tl', 'tr', 'br', 'bl'].map(c => config[`projector_corner_${c}_x`])).toEqual([200, 200, 200, 200])
    expect(config.projector_corner_tl_y).toBe(0)
  })

  it('refuses to fold the picture over itself', async () => {
    const { wrapper, config } = mountProjector()
    await drag(wrapper, '#projector_handle_tl', [0, 0], [900, 900])
    expect(config.projector_corner_tl_x).toBe(0)
  })

  it('ignores and reports typed corners that fold the picture', () => {
    const { wrapper } = mountProjector({ projector_corner_tl_x: 900, projector_corner_tl_y: 900 })
    expect(outline(wrapper)).toBe('0.0,0.0 1600.0,0.0 1600.0,900.0 0.0,900.0')
    expect(wrapper.text()).toContain('config.projector_corners_invalid')
  })

  it('moves the selected corner with the arrow keys', async () => {
    const { wrapper, config } = mountProjector()
    await wrapper.get('#projector_handle_br').trigger('keydown', { key: 'ArrowLeft' })
    await wrapper.get('#projector_handle_br').trigger('keydown', { key: 'ArrowUp', shiftKey: true })
    expect(config.projector_corner_br_x).toBe(-1)
    expect(config.projector_corner_br_y).toBe(-10)
  })

  it('keeps sending while a corner keeps moving, one request at a time', async () => {
    const { wrapper } = mountProjector()
    for (let i = 1; i <= 10; ++i) {
      await wrapper.get('#projector_corner_tl_x').setValue(i)
      await vi.advanceTimersByTimeAsync(20)
    }
    await vi.advanceTimersByTimeAsync(200)
    const calls = globalThis.fetch.mock.calls
    expect(calls.length).toBeGreaterThan(2)
    expect(calls.length).toBeLessThan(10)
    expect(JSON.parse(calls.at(-1)[1].body).projector_corner_tl_x).toBe(10)
  })

  it('accepts settings codes from before the corners existed', async () => {
    const { wrapper, config } = mountProjector({ projector_corner_tl_x: 50 })
    await wrapper.get('#projector_paste').setValue('SPJ1:0,0,15,5,0,100,100')
    await wrapper.get('#projector_apply').trigger('click')
    expect(config.projector_margin_top).toBe(15)
    expect(config.projector_corner_tl_x).toBe(0)
  })

  it('resets every option to its neutral value', async () => {
    const { wrapper, config } = mountProjector({ projector_margin_left: 12, projector_corner_bl_y: -40, projector_contrast: 150, projector_brightness: -20 })
    await wrapper.get('#projector_reset').trigger('click')
    expect(config.projector_margin_left).toBe(0)
    expect(config.projector_contrast).toBe(100)
    expect(config.projector_brightness).toBe(0)
    expect(config.projector_corner_bl_y).toBe(0)
  })

  it('shows a settings code and applies a pasted one', async () => {
    const { wrapper, config } = mountProjector({ projector_margin_top: 15, projector_margin_bottom: 5 })
    expect(wrapper.get('#projector_code').element.value).toBe('SPJ2:0,0,15,5,0,100,100,0,0,0,0,0,0,0,0')
    await wrapper.get('#projector_paste').setValue('SPJ2:5,5,10,0,20,120,90,25,-10,0,0,0,0,0,0')
    await wrapper.get('#projector_apply').trigger('click')
    expect(config.projector_margin_left).toBe(5)
    expect(config.projector_brightness).toBe(20)
    expect(config.projector_contrast).toBe(120)
    expect(config.projector_saturation).toBe(90)
    expect(config.projector_corner_tl_x).toBe(25)
  })

  it('rejects an invalid settings code without changing anything', async () => {
    const { wrapper, config } = mountProjector()
    await wrapper.get('#projector_paste').setValue('SPJ2:99,0,0,0,0,100,100,0,0,0,0,0,0,0,0')
    await wrapper.get('#projector_apply').trigger('click')
    expect(config.projector_margin_left).toBe(0)
    expect(wrapper.text()).toContain('config.projector_code_invalid')
  })
})
