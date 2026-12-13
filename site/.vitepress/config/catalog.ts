import type { DefaultTheme } from 'vitepress'
import { readdirSync, statSync } from 'node:fs'
import { join, resolve } from 'node:path'

// 站点上"册"的数据:标题、入口、说明、所属学习路径。篇数和编数从 document/ 的目录数出来,
// 不手填。挂在 themeConfig.bfCatalog 上,由 VitePress 序列化给前端,首页和篇首元数据读的都是这一份。

const DOCS_ROOT = resolve(import.meta.dirname, '../../../document')

export type Lane = 'trunk' | 'rtos' | 'uboot' | 'grub'

export interface UpstreamRepo {
  name: string
  /** 提交页地址前缀,后面直接拼提交号 */
  commitUrlPrefix: string
}

export interface VolumeInfo {
  key: string
  dir: string
  title: string
  /** 侧栏和路径图里用的短名 */
  short: string
  link: string
  lane: Lane
  blurb: string
  chapters: number
  parts: number
  unit: '页' | '篇'
  upstream?: UpstreamRepo
}

function countChapters(dir: string): number {
  let n = 0
  for (const name of readdirSync(dir)) {
    const full = join(dir, name)
    if (name.startsWith('.') || name === 'index.md') continue
    if (statSync(full).isDirectory()) n += countChapters(full)
    else if (name.endsWith('.md')) n++
  }
  return n
}

function countParts(dir: string): number {
  let n = 0
  for (const name of readdirSync(dir)) {
    const full = join(dir, name)
    if (statSync(full).isDirectory() && countChapters(full) > 0) n++
  }
  return n
}

export const UPSTREAM: Record<string, UpstreamRepo> = {
  'MCUboot': { name: 'MCUboot', commitUrlPrefix: 'https://github.com/mcu-tools/mcuboot/commit/' },
  'FreeRTOS-Kernel': { name: 'FreeRTOS-Kernel', commitUrlPrefix: 'https://github.com/FreeRTOS/FreeRTOS-Kernel/commit/' },
  'RT-Thread': { name: 'RT-Thread', commitUrlPrefix: 'https://github.com/RT-Thread/rt-thread/commit/' },
  'U-Boot': { name: 'U-Boot', commitUrlPrefix: 'https://github.com/u-boot/u-boot/commit/' },
  'GNU GRUB': { name: 'GNU GRUB', commitUrlPrefix: 'https://git.savannah.gnu.org/cgit/grub.git/commit/?id=' },
}

const DEFS: Array<Omit<VolumeInfo, 'chapters' | 'parts'>> = [
  {
    key: 'journey', dir: 'journey', title: '旅程', short: '旅程', link: '/journey/', lane: 'trunk', unit: '页',
    blurb: '第一章从复位之后手里有什么讲起，写出在 QEMU 里打出 hello world 的固件，再用 objdump、nm 和 gdb 亲眼核对固件最前面的 8 个字节。',
  },
  {
    key: 'vol0', dir: 'tutorials/vol0-fundamentals', title: '总纲 · 启动原理与源码读法', short: '总纲', link: '/tutorials/vol0-fundamentals/', lane: 'trunk', unit: '篇',
    blurb: '十条链段从复位讲到交给应用。每一步先看 bootflint 与 RT-Thread 的源码，U-Boot、GRUB、MCUboot 在同样的位置各走一遍。',
  },
  {
    key: 'vol1', dir: 'tutorials/vol1-mcuboot', title: 'MCUboot 源码册', short: 'MCUboot', link: '/tutorials/vol1-mcuboot/', lane: 'rtos', unit: '篇',
    blurb: '镜像格式、flash 分区与槽位、启动决策、校验、换版与恢复、串口救援、移植层，最后一编是测试与对照。',
    upstream: UPSTREAM['MCUboot'],
  },
  {
    key: 'vol2', dir: 'tutorials/vol2-freertos-kernel', title: 'FreeRTOS-Kernel 源码册', short: 'FreeRTOS-Kernel', link: '/tutorials/vol2-freertos-kernel/', lane: 'rtos', unit: '篇',
    blurb: '从启动程序交接之后内核这一侧读起：移植层、调度器启动、任务切换、tick 与延时、队列与信号量、堆、TrustZone。',
    upstream: UPSTREAM['FreeRTOS-Kernel'],
  },
  {
    key: 'vol3', dir: 'tutorials/vol3-rt-thread', title: 'RT-Thread 源码册', short: 'RT-Thread', link: '/tutorials/vol3-rt-thread/', lane: 'rtos', unit: '篇',
    blurb: 'Blue Pill 最小集上从向量表的第一跳读到板级时钟、自动初始化、设备框架、线程调度，再核对与 bootloader 的交接，最后交代 QEMU 的边界。',
    upstream: UPSTREAM['RT-Thread'],
  },
  {
    key: 'vol4', dir: 'tutorials/vol4-uboot', title: 'U-Boot 源码册', short: 'U-Boot', link: '/tutorials/vol4-uboot/', lane: 'uboot', unit: '篇',
    blurb: '主线板 qemu_arm64_defconfig，从第一条指令沿初始化调用序列读到 main_loop、驱动模型、存储、环境变量、标准启动，再往后是升级与救援。',
    upstream: UPSTREAM['U-Boot'],
  },
  {
    key: 'vol5', dir: 'tutorials/vol5-grub', title: 'GRUB 源码册', short: 'GRUB', link: '/tutorials/vol5-grub/', lane: 'grub', unit: '篇',
    blurb: '主线平台 arm64-efi，从手册骨架读到装载 Linux、安全与调试，最后一编换成拿 bootflint 自己跟 GRUB 对照。',
    upstream: UPSTREAM['GNU GRUB'],
  },
]

export const LANES: Array<{ key: Lane; title: string; description: string }> = [
  { key: 'trunk', title: '主干', description: '先动手，再建立整条启动链的地图' },
  { key: 'rtos', title: 'RTOS 线', description: 'Cortex-M 上从启动程序交给内核的那一刻读起' },
  { key: 'uboot', title: 'U-Boot 线', description: 'ARM64 的 QEMU virt 上从第一条指令读到 Linux 内核入口' },
  { key: 'grub', title: 'GRUB 线', description: 'arm64-efi 上从固件交出控制权读到内核接手' },
]

export const VOLUMES: VolumeInfo[] = DEFS.map(def => {
  const dir = join(DOCS_ROOT, def.dir)
  return { ...def, chapters: countChapters(dir), parts: countParts(dir) }
})

/** 挂到 themeConfig 上的精简版:去掉目录等构建期字段 */
export interface CatalogData {
  volumes: Array<Omit<VolumeInfo, 'dir' | 'key'> & { key: string }>
  lanes: typeof LANES
}

declare module 'vitepress' {
  namespace DefaultTheme {
    interface Config {
      bfCatalog?: CatalogData
    }
  }
}

export function clientCatalog(): CatalogData {
  return {
    volumes: VOLUMES.map(({ key, title, short, link, lane, blurb, chapters, parts, unit, upstream }) => ({
      key, title, short, link, lane, blurb, chapters, parts, unit, upstream,
    })),
    lanes: LANES,
  }
}
