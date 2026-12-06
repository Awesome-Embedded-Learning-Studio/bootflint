import type MarkdownIt from 'markdown-it'
import type Token from 'markdown-it/lib/token.mjs'
import { dirname, isAbsolute, relative, resolve } from 'node:path'

// 文档里有几十条链接从教程指到仓库里的源码(src/startup.S、CMakeLists.txt 这些),
// 目标在文档目录之外,站点上会是死链。这里在渲染时把它们改写成 GitHub 的文件页,
// 源码里的相对路径原样保留,在 GitHub 上浏览仓库时照样能点。
export interface SourceLinkOptions {
  repoRoot: string
  docsRoot: string
  repoUrl: string
  branch: string
}

const EXTERNAL = /^(?:[a-z][a-z0-9+.-]*:|\/|#)/i

function inside(root: string, target: string): boolean {
  return target === root || target.startsWith(root + '/')
}

// 行内代码默认不带 v-pre,里面出现 {{ }} 时 Vue 会当成模板表达式去算
// (vol1 的 CI 矩阵那篇就写着 `${{ matrix.features }}`)。给所有行内 code 加上 v-pre,
// 围栏代码块 VitePress 自己已经加了。
export function inlineCodeVPre(md: MarkdownIt): void {
  const render = md.renderer.rules.code_inline
    ?? ((tokens, idx, options, _env, self) => self.renderToken(tokens, idx, options))
  md.renderer.rules.code_inline = (tokens, idx, options, env, self) => {
    tokens[idx].attrSet('v-pre', '')
    return render(tokens, idx, options, env, self)
  }
}

export function sourceLinkPlugin(md: MarkdownIt, opts: SourceLinkOptions): void {
  md.core.ruler.after('inline', 'bootflint-source-links', state => {
    const envPath: string | undefined = state.env?.path ?? state.env?.relativePath
    if (!envPath) return
    const sourceFile = isAbsolute(envPath) ? envPath : resolve(opts.repoRoot, envPath)

    // 行内级的 token(link_open、text 这些)都挂在 inline token 的 children 下
    for (const block of state.tokens) {
      if (block.type !== 'inline' || !block.children) continue
      for (const tok of block.children as Token[]) {
        if (tok.type !== 'link_open') continue
        rewrite(tok)
      }
    }

    function rewrite(tok: Token): void {
      const href = tok.attrGet('href')
      if (!href || EXTERNAL.test(href)) return

      const hashAt = href.indexOf('#')
      const file = hashAt >= 0 ? href.slice(0, hashAt) : href
      const hash = hashAt >= 0 ? href.slice(hashAt) : ''
      if (!file) return

      let target: string
      try {
        target = resolve(dirname(sourceFile), decodeURIComponent(file))
      } catch {
        return
      }
      if (inside(opts.docsRoot, target)) return
      if (!inside(opts.repoRoot, target)) return

      const rel = relative(opts.repoRoot, target)
      tok.attrSet('href', `${opts.repoUrl}/blob/${opts.branch}/${rel}${hash}`)
      tok.attrSet('target', '_blank')
      tok.attrSet('rel', 'noopener')
    }
  })
}
