import { existsSync,readFileSync,statSync } from 'node:fs';
import assert from 'node:assert/strict';
import { site,base,sidebar } from '../routes.mjs';
const pages = sidebar.flatMap(group=>group.items.map(({slug})=>base+'/'+(slug==='index'?'':slug+'/')));
const links=new Set();
const ids=new Map();
for(const page of pages) {
  const source=readFileSync('dist'+page.slice(base.length)+'index.html','utf8');
  assert(source.includes('data-pagefind-body') && source.includes('lang="zh-CN"'),page);
  assert(!source.includes('href="~/') && !source.includes('/DshanControl/'),page);
  ids.set(page,new Set([...source.matchAll(/\sid="([^"]+)"/g)].map(x=>x[1])));
  for(const [,href] of source.matchAll(/\s(?:href|src)="([^"]+)"/g)) {
    const url=new URL(href,site+page);
    if (url.origin!==site) continue;
    assert(url.pathname.startsWith(base+'/'),page+' points outside this project: '+href);
    const path='dist'+decodeURIComponent(url.pathname.slice(base.length))+(url.pathname.endsWith('/')?'index.html':'');
    assert(existsSync(path) && statSync(path).size>0,page+' missing '+href);
    links.add(url.href);
  }
}
for(const href of links) {
  const {pathname,hash}=new URL(href);
  if(hash && ids.has(pathname)) assert(ids.get(pathname).has(decodeURIComponent(hash.slice(1))),href);
}
for(const path of pages) assert(links.has(site+path),'Orphan guide '+path);
assert(existsSync('dist/pagefind/pagefind.js'));
console.log(pages.length+' Chinese guides, '+links.size+' internal links and local search checked.');
