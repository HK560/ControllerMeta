import type { ToolManifest } from '../../types'
import DeviceInfoDumpIcon from './DeviceInfoDumpIcon.vue'

export const deviceInfoDumpManifest: ToolManifest = {
  id: 'device-info-dump',
  titleKey: 'tools.items.device_info_dump.title',
  descriptionKey: 'tools.items.device_info_dump.description',
  category: 'diagnostics',
  icon: DeviceInfoDumpIcon,
  component: () => import('./DeviceInfoDumpTool.vue'),
  window: {
    defaultWidth: 1140,
    defaultHeight: 780,
    minWidth: 840,
    minHeight: 580,
    singleton: true,
  },
  subscriptions: ['device_list'],
}
