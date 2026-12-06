import type { DefaultTheme } from 'vitepress'
import { existsSync, readdirSync, readFileSync, statSync } from 'node:fs'
import { basename, join, resolve } from 'node:path'

type SidebarItem = DefaultTheme.SidebarItem
type Sidebar = DefaultTheme.Sidebar

// 侧栏直接从 document/ 的目录树生成,不另抄一份目录。
// 每册的结构是 index.md 加若干"编"目录,编目录里是篇;篇的标题取 frontmatter 的 title,
// 编的名字取各册 index.md 里 "## 编X 名称（`目录名/`）" 这一行。
const DOCS_ROOT = resolve(import.meta.dirname, '../../../document')

interface Volume {
  dir: string
  prefix: string
}

const VOLUMES: Volume[] = [
  { dir: 'journey', prefix: '/journey' },
  { dir: 'tutorials/vol0-fundamentals', prefix: '/tutorials/vol0-fundamentals' },
  { dir: 'tutorials/vol1-mcuboot', prefix: '/tutorials/vol1-mcuboot' },
  { dir: 'tutorials/vol2-freertos-kernel', prefix: '/tutorials/vol2-freertos-kernel' },
  { dir: 'tutorials/vol3-rt-thread', prefix: '/tutorials/vol3-rt-thread' },
  { dir: 'tutorials/vol4-uboot', prefix: '/tutorials/vol4-uboot' },
  { dir: 'tutorials/vol5-grub', prefix: '/tutorials/vol5-grub' },
]

const CN_DIGITS = '零一二三四五六七八九十'

function cnNumber(n: number): string {
  if (n <= 10) return CN_DIGITS[n]
  if (n < 20) return '十' + CN_DIGITS[n - 10]
  return CN_DIGITS[Math.floor(n / 10)] + '十' + (n % 10 ? CN_DIGITS[n % 10] : '')
}

function readText(file: string): string {
  return existsSync(file) ? readFileSync(file, 'utf-8') : ''
}

// 只取顶层标量,够读 title 和 order 用
function readFrontmatter(file: string): Record<string, string> {
  const m = readText(file).match(/^---\r?\n([\s\S]*?)\r?\n---/)
  const out: Record<string, string> = {}
  if (!m) return out
  for (const line of m[1].split(/\r?\n/)) {
    const kv = line.match(/^([A-Za-z_][\w-]*):\s*(.*)$/)
    if (kv) out[kv[1]] = kv[2].trim()
  }
  return out
}

function unquote(s: string): string {
  const m = s.match(/^(["'])([\s\S]*)\1$/)
  return m ? m[2] : s
}

// 侧栏文字经 v-html 渲染,先转义;标题里的反引号是正文用的,侧栏里去掉
function display(s: string): string {
  return s.replace(/`/g, '').replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;')
}

function humanize(name: string): string {
  return name.replace(/^\d+-/, '').replace(/[-_]/g, ' ')
}

function pageTitle(file: string, fallback: string): string {
  const title = readFrontmatter(file).title
  if (title) return display(unquote(title))
  const h1 = readText(file).match(/^#\s+(.+)$/m)
  return h1 ? display(h1[1].replace(/\{.*?\}/g, '').trim()) : fallback
}

function chapterOrder(file: string, fallbackName: string): number {
  const order = Number(readFrontmatter(file).order)
  if (Number.isFinite(order)) return order
  const m = fallbackName.match(/^(\d+)(?:-(\d+))?/)
  return m ? Number(m[2] ?? m[1]) : Number.POSITIVE_INFINITY
}

// "## 编一 启动总图与读法（`01-boot-map/`，beginner）" -> 01-boot-map -> 编一 启动总图与读法
function partLabels(indexFile: string): Map<string, string> {
  const labels = new Map<string, string>()
  const re = /^## (编[一二三四五六七八九十]+ .+?)（`([^`/]+)\/`/gm
  for (const m of readText(indexFile).matchAll(re)) labels.set(m[2], display(m[1]))
  return labels
}

function listDir(dir: string): string[] {
  if (!existsSync(dir)) return []
  return readdirSync(dir).filter(name => !name.startsWith('.')).sort((a, b) => a.localeCompare(b, 'en', { numeric: true }))
}

function chapterItems(dir: string, urlPrefix: string): SidebarItem[] {
  const files = listDir(dir).filter(name => name.endsWith('.md') && name !== 'index.md')
  return files
    .map(name => {
      const full = join(dir, name)
      const fm = readFrontmatter(full)
      const title = fm.title ? display(unquote(fm.title)) : pageTitle(full, humanize(name.replace(/\.md$/, '')))
      return {
        name,
        order: chapterOrder(full, name),
        text: title,
        link: `${urlPrefix}/${name.replace(/\.md$/, '')}`,
      }
    })
    .sort((a, b) => a.order - b.order || a.name.localeCompare(b.name, 'en', { numeric: true }))
    .map(({ text, link }) => ({ text, link }))
}

// 编目录没有 index.md 时,用编里第一篇的 chapter 凑一个名字,例如 "第一章";篇数由徽标另带
function groupFallbackLabel(dir: string, files: string[]): string {
  const first = files
    .map(name => ({ name, order: chapterOrder(join(dir, name), name) }))
    .sort((a, b) => a.order - b.order)[0]
  if (!first) return humanize(basename(dir))
  const chapter = Number(readFrontmatter(join(dir, first.name)).chapter)
  return Number.isFinite(chapter) ? `第${cnNumber(chapter)}章` : humanize(basename(dir))
}

function volumeSidebar(vol: Volume): SidebarItem[] {
  const dir = join(DOCS_ROOT, vol.dir)
  const indexFile = join(dir, 'index.md')
  const labels = partLabels(indexFile)
  const items: SidebarItem[] = []

  for (const name of listDir(dir)) {
    const full = join(dir, name)
    if (statSync(full).isDirectory()) {
      const files = listDir(full).filter(f => f.endsWith('.md') && f !== 'index.md')
      if (files.length === 0) continue
      const label = labels.get(name) ?? groupFallbackLabel(full, files)
      items.push({
        // 编名后面带篇数,侧栏里一眼看得出这一编有多长
        text: `${label} <span class="bf-count" title="${files.length} 篇">${files.length}</span>`,
        collapsed: true,
        items: chapterItems(full, `${vol.prefix}/${name}`),
      })
    } else if (name.endsWith('.md') && name !== 'index.md') {
      items.push({ text: pageTitle(full, humanize(name)), link: `${vol.prefix}/${name.replace(/\.md$/, '')}` })
    }
  }

  const overview = pageTitle(indexFile, humanize(basename(vol.dir)))
  return [{ text: overview, link: `${vol.prefix}/` }, ...items]
}

function tutorialsOverview(): SidebarItem[] {
  return [
    { text: '教程', link: '/tutorials/' },
    ...VOLUMES.filter(v => v.dir.startsWith('tutorials/')).map(v => ({
      text: pageTitle(join(DOCS_ROOT, v.dir, 'index.md'), humanize(basename(v.dir))),
      link: `${v.prefix}/`,
    })),
  ]
}

export function buildSidebar(): Sidebar {
  const sidebar: Sidebar = { '/tutorials/': tutorialsOverview() }
  for (const vol of VOLUMES) sidebar[`${vol.prefix}/`] = volumeSidebar(vol)
  return sidebar
}
