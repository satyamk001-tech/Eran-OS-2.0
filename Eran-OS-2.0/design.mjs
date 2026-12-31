// Eran Street Pop — each sprite has a die-cut rim and an offset ink layer.
import {writeFileSync} from 'node:fs'
const dir=new URL('./desktop/assets/',import.meta.url)
const K='#090915',W='#fff6db',Y='#ffdc00',R='#ff411c',P='#ff399e',T='#13ebda',B='#0978ff',V='#9561ff',L='#aeff39'
const p=(d,c=K,s=0)=>'<path d="'+d+'" fill="'+c+'" stroke="'+(s?K:'none')+'" stroke-width="'+s+'"/>'
const line=(d,c=K,s=3)=>'<path d="'+d+'" fill="none" stroke="'+c+'" stroke-width="'+s+'"/>'
const disc=(x,y,r,c,s=0)=>'<circle cx="'+x+'" cy="'+y+'" r="'+r+'" fill="'+c+'" stroke="'+(s?K:'none')+'" stroke-width="'+s+'"/>'
const rot=(n,d)=>'<g transform="rotate('+n+' 32 32)">'+d+'</g>'
const seq=(n,fn)=>Array.from({length:n},(_,i)=>fn(i)).join('')
function cut(name,art){
 const rim=(col,width)=>art.replace(/fill="(?!none)[^"]+"/g,'fill="'+col+'"').replace(/stroke="[^"]+"/g,'stroke="'+col+'"').replace(/stroke-width="([^"]+)"/g,(_,s)=>'stroke-width="'+(Number(s)+width)+'"')
 const layers='<g transform="translate(2 3)">'+rim(K,7)+'</g>'+rim(W,5)+art
 writeFileSync(new URL(name+'.svg',dir),'<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64" viewBox="0 0 64 64"><g stroke-linejoin="round" stroke-linecap="round" transform="translate(1 1) scale(.94)">'+layers+'</g></svg>')
}
const star=(x,y)=>'<g transform="translate('+x+' '+y+')">'+p('M0 -9 2 -2 9 0 2 2 0 9 -2 2 -9 0 -2 -2Z',W,1.5)+'</g>'
const bolt=p('M36 19 21 36H31L26 48 45 29H34L42 19Z',Y,1.4)
const shine=p('M13 21 18 15H31L18 18Z',W)
const streak=line('M38 49l4-5m2 5 4-5',K,2)
const E=p('M8 24 18 11H57L47 24ZM6 39 16 27H46L36 39ZM7 54 17 42H53L43 54Z',R,2.8)
cut('eran',E);cut('mark',E)
cut('grid',rot(-9,seq(4,i=>'<g transform="translate('+i%2*24+' '+Math.floor(i/2)*24+')">'+p('M10 14 15 9H30V25L25 30H10Z',[Y,P,T,V][i],3)+line('M14 18l4-5',W,2)+'</g>')))
cut('files',p('M9 51 7 17 13 11H29L34 17 53 15 54 44Z',Y,3)+p('M10 50 18 22 53 18 57 24 49 51Z',B,3)+p('M12 47 22 39 48 36 48 49 11 49Z','#1042cc')+line('M20 29l2-4 21-2',W,2.5)+rot(5,bolt))
cut('web',rot(-18,disc(32,32,21,R,3)+line('M12 28H52M14 42H49M32 11C18 15 18 49 32 53C46 49 46 15 32 11M32 11V52',K,2)+p('M13 24C-7 26 2 41 32 41S71 26 51 24L52 29C63 34 1 34 12 29Z',Y,2.4)+line('M19 21l5-4',W,3)))
cut('terminal',p('M6 46 11 16 18 10H54L58 16 53 47 46 54H12Z',Y,3)+p('M14 44 18 20H51L47 44Z')+line('M23 26l7 6-9 6m12 0h7',W,3.5)+line('M40 15h9',K,2)+streak+shine)
cut('music',p('M19 39V17L52 7V42C49 53 31 53 35 42Q37 36 43 37V22L28 27V45C24 59 4 57 10 45Q13 39 19 39Z',P,3)+line('M23 24v-4l17-5M14 47l4-3',W,2.6)+star(12,12))
cut('settings',rot(10,p('M26 7H38L40 14 46 17 53 16 58 26 52 31 52 35 57 40 51 50 44 48 39 51 37 57H25L23 50 17 47 11 49 6 39 11 34 11 29 6 24 12 14 19 16 24 13Z',T,3)+disc(32,32,11,W,3)+disc(32,32,6,K)+line('M16 27l6-7',W,3)+streak))
cut('calendar',p('M9 17 14 12H54V47L48 54H9Z',W,3)+p('M9 26V17L14 12H54V26Z',R,2.5)+line('M21 8v10M42 8v10',K,5))
cut('photos',rot(-10,p('M8 14H55V52H8Z',W,3)+p('M13 19H50V45H13Z',V,2)+disc(39,28,6,Y,1.8)+p('M13 40 24 26 34 38 41 33 50 42V45H13Z',T,2))+star(50,15))
cut('editor',rot(-5,p('M12 10H48V53H12Z',W,3)+line('M18 18H39M18 26H32M18 34H25')+p('M24 46 27 34 49 11 57 19 35 42Z',Y,3)+p('M43 17 49 11 57 19 51 25Z',P,2)+p('M24 46 27 34 35 42Z',K)))
cut('focus',line('M26 7H38M32 8V17M46 20l5-5',K,5)+disc(32,35,21,T,3)+disc(32,35,15,W,2)+p('M32 35V20A15 15 0 0 1 47 35Z',R,2)+line('M32 35l-6 6'))
cut('notes',rot(7,p('M11 13H53V39L39 54H11Z',Y,3)+p('M39 54V39H53Z',W,2)+line('M19 25H43M19 33H36M19 41H27')+p('M23 7H41L39 17H21Z',P,2)))
cut('store',p('M9 53 14 20H50L55 53Z',P,3)+line('M22 25V17C22 4 42 4 42 17V25',K,4)+star(33,36))
cut('calc',rot(7,p('M13 8H51V55H13Z',V,3)+p('M18 14H46V25H18Z',L,2)+seq(6,i=>disc(21+11*(i%3),33+Math.floor(i/3)*12,4,i%3==2?Y:W,2))))
cut('archive',p('M9 20 32 9 55 20V44L32 56 9 44Z',Y,3)+p('M32 32 55 20V44L32 56Z',R,2)+line('M9 20 32 32')+p('M17 16 24 13 47 24V35L40 39V28Z'))
cut('pdf',rot(-7,p('M14 8H39L50 20V55H14Z',R,3)+p('M39 8V20H50Z',W,2)+line('M21 45Q29 27 42 40Q30 39 31 24Q30 43 21 45',W,3)))
cut('monitor',p('M9 13H55V46H9Z',B,3)+p('M14 18H50V41H14Z')+line('M15 31H23L28 23 34 37 40 28H48',L)+line('M32 47V53M21 54H43',K,4))
cut('radio',seq(3,i=>line('M'+(7+7*i)+' '+(23+i*8)+' Q32 '+(3+i*13)+' '+(57-i*7)+' '+(23+i*8),K,8)+line('M'+(7+7*i)+' '+(23+i*8)+' Q32 '+(3+i*13)+' '+(57-i*7)+' '+(23+i*8),[T,B,P][i],4))+disc(32,49,5,Y,2))
cut('audio',rot(9,seq(5,i=>{let h=[8,16,22,13,7][i];return line('M'+(12+i*10)+' '+(32-h)+'v'+h*2,K,9)+line('M'+(12+i*10)+' '+(32-h)+'v'+h*2,[P,Y,T,L,V][i],4.7)})))
cut('generic',seq(3,i=>p('M9 '+(42-i*11)+'l23-12 23 12-23 12Z',[P,Y,T][i],3)))
