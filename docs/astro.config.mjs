import { defineConfig } from 'astro/config';
import starlight from '@astrojs/starlight';
import { unified } from '@astrojs/markdown-remark';
import { visit } from 'unist-util-visit';
import { base, site, sidebar, repository } from './routes.mjs';

// Make direct firmware links download consistently across browsers.
function links() {
  return tree => visit(tree, 'link', node => {
    if (node.url.startsWith(base+'/files/') && /\.(uf2|hex)$/.test(node.url)) {
      node.data ??= {};
      node.data.hProperties = { ...node.data.hProperties, download: true };
    }
  });
}

export default defineConfig({
  site, base, trailingSlash: 'always',
  markdown: { processor: unified({ remarkPlugins: [links] }) },
  integrations: [starlight({
    title: 'DShanMCU-MRC',
    description: 'DShanMCU-MRC V1.0 中文使用手册。瑞萨 RA8T2 主板接线、UF2 烧录、系统示例、外设调试和硬件资料。',
    locales: { root: { label: '简体中文', lang: 'zh-CN' } },
    favicon: '/chip.svg',
    logo: { src: './src/assets/chip.svg' },
    social: [{ icon: 'github', label: 'GitHub', href: repository }],
    sidebar, customCss: ['./src/styles/custom.css'],
    head: [{tag:'meta', attrs:{name:'theme-color',content:'#1766d5'}}],
  })],
});
