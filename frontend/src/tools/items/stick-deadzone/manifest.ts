import type { ToolManifest } from '../../types'
import StickDeadzoneIcon from './StickDeadzoneIcon.vue'

export const stickDeadzoneManifest: ToolManifest = {
  id: 'stick-deadzone',
  titleKey: 'tools.items.stick_deadzone.title',
  descriptionKey: 'tools.items.stick_deadzone.description',
  category: 'diagnostics',
  icon: StickDeadzoneIcon,
  component: () => import('./StickDeadzoneTool.vue'),
  window: {
    defaultWidth: 960,
    defaultHeight: 640,
    minWidth: 760,
    minHeight: 560,
    singleton: true,
  },
  subscriptions: ['device_list', 'gamepad_stream'],
}
