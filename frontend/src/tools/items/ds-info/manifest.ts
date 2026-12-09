import type { ToolManifest } from '../../types'
import DsInfoIcon from './DsInfoIcon.vue'

export const dsInfoManifest: ToolManifest = {
  id: 'ds-info',
  titleKey: 'tools.items.ds_info.title',
  descriptionKey: 'tools.items.ds_info.description',
  category: 'hardware',
  icon: DsInfoIcon,
  component: () => import('./DsInfoTool.vue'),
  window: {
    defaultWidth: 680,
    defaultHeight: 760,
    minWidth: 520,
    minHeight: 520,
    singleton: true,
  },
  subscriptions: ['device_list'],
}
