import type { DefaultTheme } from 'vitepress'

export const REPO_URL = 'https://github.com/Awesome-Embedded-Learning-Studio/bootflint'
export const REPO_BRANCH = 'main'

export const nav: DefaultTheme.NavItem[] = [
  { text: '旅程', link: '/journey/' },
  {
    text: '教程',
    link: '/tutorials/',
    items: [
      { text: '总纲 · 启动原理与源码读法', link: '/tutorials/vol0-fundamentals/' },
      { text: 'MCUboot 源码册', link: '/tutorials/vol1-mcuboot/' },
      { text: 'FreeRTOS-Kernel 源码册', link: '/tutorials/vol2-freertos-kernel/' },
      { text: 'RT-Thread 源码册', link: '/tutorials/vol3-rt-thread/' },
      { text: 'U-Boot 源码册', link: '/tutorials/vol4-uboot/' },
      { text: 'GRUB 源码册', link: '/tutorials/vol5-grub/' },
    ],
  },
  // 仓库入口只留顶栏右侧的图标,这里不再放一个文字链
]
