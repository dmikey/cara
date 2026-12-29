// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise both transport paths offline. Neither is allowed to send on preview.
const assert=require('node:assert/strict');
const fs=require('node:fs');
const vm=require('node:vm');
const {webcrypto}=require('node:crypto');
const html=fs.readFileSync(__dirname+'/public/index.html','utf8');
const source=fs.readFileSync(__dirname+'/public/form.js','utf8');
async function exercise(native) {
    const nodes={};
    for(const [,id] of html.matchAll(/id="([^"]+)"/g))
        nodes[id]={hidden:true,click(){this.onclick()},setAttribute(){},value:'',focus(){},removeAttribute(key){delete this[key]}};
    nodes.include.checked=true;
    const messages=[];
    const send=async body=>{messages.push(body);return {ticket:'123'}};
    const document={getElementById:id=>nodes[id],querySelector:()=>({remove(){}})};
    const window={scrollTo(){},caraDraft:{game:'WarioWare Gold',photo:'abcd',details:'Example'},webkit:{messageHandlers:{caraReport:{postMessage:send}}}};
    vm.runInNewContext(source,{document,window,URLSearchParams,crypto:webcrypto,
        history:{replaceState(){}},location:{protocol:native?'file:':'https:',hash:'#diagnostics=Example'},
        fetch:async (path,options)=>{
            assert(!native);assert.equal(path,'/api/reports');
            return {ok:true,json:()=>send(JSON.parse(options.body))};
        }});
    const preview=()=>nodes.details.onsubmit({preventDefault(){}});
    if(native) {
        assert.equal(nodes.game.value,'WarioWare Gold');
        assert.equal(nodes.game.required,false);
    } else nodes.game.value='Game';
    nodes.description.value='Freeze';nodes.category.value='Crash or freeze';
    preview();
    assert.equal(nodes.tech.textContent,'Example');
    assert.equal(nodes.photo.hidden,!native);
    nodes.edit.onclick();nodes.remove.onclick();
    nodes.include.checked=false;nodes.include.onchange();
    nodes.description.value='Freeze at menu';preview();
    assert.equal(messages.length,0);
    assert(nodes.info.hidden && nodes.photo.hidden);
    await nodes.send.onclick();
    assert.equal(messages.length,1);
    assert.equal(messages[0].reviewed,true);
    assert.equal(messages[0].game,native?'WarioWare Gold':'Game');
    assert.equal(messages[0].description,'[Crash or freeze] Freeze at menu');
    assert.equal(messages[0].diagnostics,'');
    assert.equal(messages[0].screenshot,'');
    assert.match(nodes.hint.textContent,/123/);
}
Promise.all([exercise(true),exercise(false)]).then(()=>console.log('Both preview flows passed'));
