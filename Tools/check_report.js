// Runs in an isolated, local copy of the report. No changes to the delivered page.
(() => {
  const ensure = (ok, label) => { if (!ok) throw Error(label); };
  const send = result => {
    if (parent !== window) parent.postMessage(result, '*');
    else { document.body.dataset.probe = JSON.stringify(result); }
  };
  try {
    ensure(document.body.dataset.ready === 'yes','startup');
    const test = location.hash.slice(1);
    let positions=0,variants=0;
    const fits=phase=>{
      ensure(document.documentElement.scrollWidth<=innerWidth+1, 'overflow '+phase+' '+innerWidth+' '+document.documentElement.scrollWidth);
      for(const id of ['chart','foot']){
        const s=$(id),w=s.getBoundingClientRect().width;
        ensure(w>100,'empty chart '+id);
        for(const label of s.querySelectorAll('text')){
          const box=label.getBBox();
          ensure(box.x>=-1 && box.x+box.width<=w+1,'outside '+id+' '+label.textContent);
        }
      }
    };
    if(test==='check'){
      const ids=Array.from(document.querySelectorAll('[id]'),node=>node.id);
      ensure(new Set(ids).size===ids.length,'duplicated page target');
      for (const link of document.querySelectorAll('nav a')){
        ensure(document.querySelector(link.hash)?.tagName==='SECTION','navigation target '+link.hash);
      }
      ensure($('bareValue').textContent==='103.06%' && $('goodValue').textContent==='31.96%','initial marker');
      ensure($('winner').textContent.includes('151 点'),'price');
      for(let i=0;i<4;i++){
        const pass=data.routes[i];
        $('passes').children[i].click();
        ensure(route===pass,'pass');
        fits('level'+i);
        $('peak').click();
        ensure(+$('station').value===pass.peak,'peak');
        $('first').click();
        ensure(+$('station').value===pass.first,'first');
        for(let j=0;j<pass.rows.length;j++){
          $('station').value=j;
          $('station').dispatchEvent(new Event('input'));
          ensure($('bareValue').textContent===(j>pass.first?'已断裂':pc(pass.rows[j][0])),'bare ratio');
          ensure($('goodValue').textContent===pc(pass.rows[j][1]),'reference ratio');
          ensure(!geometry.design.pin.getAttribute('transform').includes('NaN'),'joint marker');
          ++positions;
        }
        $('intact').click();
        ensure($('dashKey').hidden && geometry.barePt.getAttribute('opacity')==='0','hide extrapolation');
        pointAt({clientX:plot.getBoundingClientRect().left+geometry.x(pass.first)});
        ensure(+$('station').value===pass.first,'pointer mapping');
        fits('without extrapolation');
        $('intact').click();
      }
      for(let level of [3,4]){
        $('windStages').querySelector('[data-level="'+level+'"]').click();
        for(let wind of $('wind').options)for(let side of $('lateral').options)for(let ends of $('ends').options){
          $('wind').value=wind.value;
          $('lateral').value=side.value;
          $('ends').value=ends.value;
          $('ends').dispatchEvent(new Event('change'));
          const measured=data.tuning[level].filter(r=>r[0]===+wind.value&&r[1]===+side.value&&r[2]===+ends.value);
          const rows=$('choices').rows;
          ensure(measured.length===6 && rows.length===6,'table size');
          for(let k=0;k<6;k++){
            ensure(rows[k].cells[3].textContent===pc(measured[k][4]) && rows[k].cells[1].textContent===measured[k][6]+' 点','variant');
            variants++;
          }
        }
      }
      for(let b of $('pickRun').querySelectorAll('button')){
        b.click();ensure($('traceHead').textContent.includes(pc(data.trials[b.dataset.run].peak)),'trial graph');
        fits('runner');
      }
      for(const button of $('steps').querySelectorAll('button')){
        button.click();
        const i=Number(button.dataset.step),st=data.station;
        ensure(button.getAttribute('aria-pressed')==='true','snapshot selection');
        ensure($('stationView').href.endsWith('/Station-'+st.images[i]+'.png') && $('stationPic').src===$('stationView').href,'station image');
        ensure($('ratioA').textContent===pc(st.instances.BP_PostBridge.ratios[i]) && $('ratioB').textContent===pc(st.instances.BP_FrailBridge.ratios[i]),'two readings');
        ensure($('deckB').textContent.includes(i===1||i===2?'0/4':'4/4'),'deck removal and repair');
        ensure($('stationTime').textContent.includes(st.sample_frames[i]),'station timestamp');
        if(i===1)ensure($('stationReason').textContent.includes('366.62%'),'redistributed load');
        fits('station '+i);
      }
      for(let i of [1,0]){
        $('movies').children[i].click();
        ensure($('openFilm').href.endsWith(i?'Walkway.mp4':'CloudSpan.mp4'),'video switch');
      }
      for(const item of document.querySelectorAll('details')) item.open=true;
      ensure($('fineTable').rows.length===4 && $('fineTable').rows[0].cells[1].textContent==='9 cm','independent review');
      ensure($('hostTable').rows.length===2 && $('hostNote').textContent.includes(data.cooked.game_binary),'standalone host');
      for (let i=0;i<2;i++){
        const cells=[...$('hostTable').rows[i].cells].map(c=>c.textContent);
        ensure(cells[1]===cells[2] && cells[3]===(i?'105.98%':'8.66%'),'Blueprint loads');
      }
      fits('open details');
      ensure(positions===1348 && variants===480,'coverage');
    }
    if(test==='pass4') choose(3);
    if(test==='pass3') choose(2);
    if(test==='peak'){choose(1);$('peak').click()}
    for(const im of document.querySelectorAll('img'))im.loading='eager';
    document.documentElement.style.scrollBehavior='auto';
    if(['pass4','pass3','peak','tuning','runner','inspection','verify'].includes(test)){
      $((test==='pass4'||test==='pass3'||test==='peak')?'routes':test).scrollIntoView({behavior:'instant'});
    }
    send({ok:true, width:innerWidth,positions,variants});
  } catch(e){ send({ok:false, width:innerWidth, error:e.message}); }
})();
