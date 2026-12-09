import type { QuickLinkItem } from './types'
import gamepadlaIcon from '../assets/images/gamepadla.png'
import dsTesterIcon from '../assets/images/ds-tester.png'

/**
 * 外部网站快捷跳转注册表
 * 新增外部快捷入口只需在此数组追加配置即可。
 */
export const QUICK_LINKS: readonly QuickLinkItem[] = [
  {
    id: 'gamepadla',
    titleKey: 'tools.quick_links.items.gamepadla.title',
    descriptionKey: 'tools.quick_links.items.gamepadla.description',
    url: 'https://gamepadla.com/',
    iconSrc: gamepadlaIcon,
  },
  {
    id: 'ds-tester',
    titleKey: 'tools.quick_links.items.ds_tester.title',
    descriptionKey: 'tools.quick_links.items.ds_tester.description',
    url: 'https://ds.daidr.me/',
    iconSrc: dsTesterIcon,
  },
]
