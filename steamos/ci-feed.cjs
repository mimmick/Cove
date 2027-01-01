// Only loaded by the virtual-display tests. No credentials enter the application.
const fs=require('node:fs')
const realFetch=global.fetch
global.fetch=(url,...args)=>{
 if(typeof url==='string'&&url.startsWith('https://api.github.com/repos/mimmick/Cove/releases?per_page=30&page=')){
  const page=Number(new URL(url).searchParams.get('page'))
  return Promise.resolve(new Response(fs.readFileSync(__dirname+'/feed-'+page+'.json')))
 }
 return realFetch(url,...args)
}
