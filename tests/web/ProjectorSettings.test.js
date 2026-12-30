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

  it('centers the full picture by default', () => {
    const { wrapper } = mountProjector()
    const style = wrapper.get('.projector-picture').attributes('style')
    expect(style).toContain('left: 0%')
    expect(style).toContain('width: 100%')
  })

  it('shrinks the picture to fit inside the margins', () => {
    const { wrapper } = mountProjector({ projector_margin_top: 20, projector_margin_bottom: 10 })
    const style = wrapper.get('.projector-picture').attributes('style')
    expect(style).toContain('width: 70%')
    expect(style).toContain('top: 20%')
  })

  it('resets every option to its neutral value', async () => {
    const { wrapper, config } = mountProjector({ projector_margin_left: 12, projector_contrast: 150, projector_brightness: -20 })
    await wrapper.get('#projector_reset').trigger('click')
    expect(config.projector_margin_left).toBe(0)
    expect(config.projector_contrast).toBe(100)
    expect(config.projector_brightness).toBe(0)
  })

  it('shows a settings code and applies a pasted one', async () => {
    const { wrapper, config } = mountProjector({ projector_margin_top: 15, projector_margin_bottom: 5 })
    expect(wrapper.get('#projector_code').element.value).toBe('SPJ1:0,0,15,5,0,100,100')
    await wrapper.get('#projector_paste').setValue('SPJ1:5,5,10,0,20,120,90')
    await wrapper.get('#projector_apply').trigger('click')
    expect(config.projector_margin_left).toBe(5)
    expect(config.projector_brightness).toBe(20)
    expect(config.projector_contrast).toBe(120)
    expect(config.projector_saturation).toBe(90)
  })

  it('rejects an invalid settings code without changing anything', async () => {
    const { wrapper, config } = mountProjector()
    await wrapper.get('#projector_paste').setValue('SPJ1:99,0,0,0,0,100,100')
    await wrapper.get('#projector_apply').trigger('click')
    expect(config.projector_margin_left).toBe(0)
    expect(wrapper.text()).toContain('config.projector_code_invalid')
  })
})
