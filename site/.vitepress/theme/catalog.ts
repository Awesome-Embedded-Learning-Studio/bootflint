import { useData } from 'vitepress'

// 前端读到的册数据,挂在 themeConfig.bfCatalog 上,由 config/catalog.ts 在构建时数好目录填进去。
export interface ClientUpstream {
  name: string
  commitUrlPrefix: string
}

export interface ClientVolume {
  key: string
  title: string
  short: string
  link: string
  lane: 'trunk' | 'rtos' | 'uboot' | 'grub'
  blurb: string
  chapters: number
  parts: number
  unit: '页' | '篇'
  upstream?: ClientUpstream
}

export interface ClientLane {
  key: ClientVolume['lane']
  title: string
  description: string
}

export interface Catalog {
  volumes: ClientVolume[]
  lanes: ClientLane[]
}

/** 只能在 setup 里调用 */
export function useCatalog(): Catalog {
  const { theme } = useData()
  return (theme.value.bfCatalog ?? { volumes: [], lanes: [] }) as Catalog
}

/** 按页面在 document/ 下的相对路径找它属于哪一册 */
export function findVolume(catalog: Catalog, relativePath: string): ClientVolume | undefined {
  const sorted = [...catalog.volumes].sort((a, b) => b.link.length - a.link.length)
  for (const vol of sorted) {
    const dir = vol.link.replace(/^\//, '')
    if (relativePath === dir + 'index.md' || relativePath.startsWith(dir)) return vol
  }
  return undefined
}

export const DIFFICULTY_LABEL: Record<string, string> = {
  beginner: '入门',
  intermediate: '进阶',
  advanced: '高级',
  入门: '入门',
  中等: '进阶',
}

export const LANGUAGE_LABEL: Record<string, string> = {
  c: 'C', C: 'C', c17: 'C17', cpp: 'C++',
  asm: '汇编', python: 'Python', shell: 'Shell', sh: 'Shell', bash: 'Shell',
  ld: '链接脚本', ldscript: '链接脚本', make: 'Makefile', Makefile: 'Makefile',
  Markdown: 'Markdown', Rust: 'Rust',
}

export function parsePlatform(platform: string): { name: string; sha?: string } {
  const m = platform.match(/^(.+?)\s+提交\s+([0-9a-f]+)$/)
  return m ? { name: m[1], sha: m[2] } : { name: platform }
}
