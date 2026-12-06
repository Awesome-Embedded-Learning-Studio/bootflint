import { defineConfig } from 'vitepress'
import { resolve } from 'node:path'
import { nav, REPO_BRANCH, REPO_URL } from './nav'
import { buildSidebar } from './sidebar'
import { clientCatalog } from './catalog'
import { inlineCodeVPre, sourceLinkPlugin } from '../plugins/source-links'
import { tableWrapPlugin } from '../plugins/table-wrap'

const PROJECT_ROOT = resolve(import.meta.dirname, '../../..')

// 中文没有空格分词,MiniSearch 默认切不开整句;用 Intl.Segmenter 按词切,
// 建索引(Node)和发查询(浏览器)两头都走这一个函数。老浏览器没有 Segmenter 时退到按字切。
function tokenize(text: string): string[] {
  const Segmenter = (Intl as unknown as { Segmenter?: new (locale: string, opt: { granularity: string }) => { segment(text: string): Iterable<{ isWordLike?: boolean; segment: string }> } }).Segmenter
  if (!Segmenter) return Array.from(text)
  const seg = new Segmenter('zh-CN', { granularity: 'word' })
  return [...seg.segment(text)].filter(s => s.isWordLike !== false).map(s => s.segment)
}

export default defineConfig({
  title: 'bootflint',
  description: '带咱们亲手写 bootloader 的系列:旅程把最小固件在 QEMU 里跑起来,六册教程沿启动链把 MCUboot、FreeRTOS、RT-Thread、U-Boot 和 GRUB 的源码各读一遍。',
  lang: 'zh-CN',
  base: '/bootflint/',
  cleanUrls: true,
  lastUpdated: true,

  // 文档留在仓库的 document/ 里,site/ 只放配置
  srcDir: '../document',

  transformPageData(pageData) {
    // VitePress 1.6 写 <meta name="description"> 时不转义双引号,属性会提前断掉,
    // 后面的文字会漏到页面上。正文里的引号已经换成中文弯引号,这里再兜一道。
    if (pageData.description) {
      let i = 0
      pageData.description = pageData.description.replace(/"/g, () => (i++ % 2 === 0 ? '“' : '”'))
    }
  },

  vite: {
    build: {
      // 本地搜索索引是一个按需加载的大块(四百页正文,约 10 MB),不是页面本身的体积
      chunkSizeWarningLimit: 12000,
    },
  },

  markdown: {
    // Shiki 双主题:浅色用 github-light 的字色,底色由 --vp-code-block-bg 另定
    theme: { light: 'github-light', dark: 'github-dark' },
    codeCopyButtonTitle: '复制代码',
    // Shiki 2.5 不带的语言映射到最接近的,免得代码块掉成纯文本还刷告警
    // (make、sh、shell 这些它自带别名,不用写)
    languageAlias: {
      ld: 'c',
      ldscript: 'c',
      dts: 'c',
      kconfig: 'ini',
      texi: 'latex',
      texinfo: 'latex',
      m4: 'shellscript',
      scons: 'python',
    },
    config(md) {
      inlineCodeVPre(md)
      md.use(tableWrapPlugin)
      md.use(sourceLinkPlugin, {
        repoRoot: PROJECT_ROOT,
        docsRoot: resolve(PROJECT_ROOT, 'document'),
        repoUrl: REPO_URL,
        branch: REPO_BRANCH,
      })
    },
  },

  themeConfig: {
    nav,
    sidebar: buildSidebar(),

    // 册的数据(篇数按目录数出来),首页的学习路径和篇首元数据读它
    bfCatalog: clientCatalog(),

    outline: {
      label: '本页目录',
      level: [2, 3],
    },

    search: {
      provider: 'local',
      options: {
        translations: {
          button: { buttonText: '搜索', buttonAriaLabel: '搜索' },
          modal: {
            displayDetails: '显示详细列表',
            resetButtonTitle: '清空搜索',
            backButtonTitle: '关闭搜索',
            noResultsText: '没有找到',
            footer: {
              selectText: '选中',
              selectKeyAriaLabel: '回车',
              navigateText: '切换',
              navigateUpKeyAriaLabel: '上箭头',
              navigateDownKeyAriaLabel: '下箭头',
              closeText: '关闭',
              closeKeyAriaLabel: 'Esc',
            },
          },
        },
        miniSearch: {
          options: { tokenize },
        },
      },
    },

    editLink: {
      pattern: `${REPO_URL}/edit/${REPO_BRANCH}/document/:path`,
      text: '在 GitHub 上编辑此页',
    },
    socialLinks: [{ icon: 'github', link: REPO_URL }],
    footer: {
      message: 'bootflint 文档',
      copyright: 'Awesome-Embedded-Learning-Studio',
    },
    docFooter: {
      prev: '上一篇',
      next: '下一篇',
    },
    // "最后更新"按中文习惯排日期,不跟浏览器的地区设置走
    lastUpdated: {
      text: '最后更新',
      formatOptions: { forceLocale: true, dateStyle: 'medium', timeStyle: 'short' },
    },
    darkModeSwitchLabel: '主题',
    sidebarMenuLabel: '目录',
    returnToTopLabel: '回到顶部',
    skipToContentLabel: '跳到正文',
  },
})
