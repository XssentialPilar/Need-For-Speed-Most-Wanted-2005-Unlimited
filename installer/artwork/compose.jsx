// Run from Photoshop's scripting interface. SOURCE holds original files only.
// This is the staging script for the source studies. Keep the finished master separate.
(function () {
    var oldUnits = app.preferences.rulerUnits, oldType = app.preferences.typeUnits;
    var oldDialogs = app.displayDialogs, initial = app.documents.length ? app.activeDocument : null;
    var c = charIDToTypeID, sid = stringIDToTypeID, d, scratch = null;
    var W = 1600, H = 1000, black = '0B1114', amber = 'F1BB56', paper = 'F1EAD3';
    function rgb(hex) { var s = new SolidColor(); s.rgb.hexValue = hex; return s; }
    function layer(name) { var a = d.artLayers.add(); a.name = name; return a; }
    function poly(v, color, opacity) {
        var l=W, r=0, t=H, b=0;
        for(var n=0;n<v.length;n++) {
            l=Math.min(l,v[n][0]);r=Math.max(r,v[n][0]);
            t=Math.min(t,v[n][1]);b=Math.max(b,v[n][1]);
        }
        if(l>=W||r<=0||t>=H||b<=0)return;
        d.selection.select(v,SelectionType.REPLACE,0,true);
        d.selection.fill(rgb(color), ColorBlendMode.NORMAL, opacity || 100);
        d.selection.deselect();
    }
    function rect(x,y,w,h,color) {
        poly([[x,y],[x+w,y],[x+w,y+h],[x,y+h]], color);
    }
    function px(v){return v.as('px');}
    function position(a,x,y) {
        a.translate(x-px(a.bounds[0]), y-px(a.bounds[1]));
    }
    function textLayer(name, txt, font, size, x, y, width, color, italic, tracking) {
        var a = layer(name);
        a.kind = LayerKind.TEXT;
        var t = a.textItem;
        t.contents = txt; t.font = font; t.size = UnitValue(size, 'px');
        t.antiAliasMethod = AntiAlias.SHARP; t.tracking = tracking || 0;
        t.fauxItalic = !!italic; t.position = [80,400]; t.color = rgb(color);
        if (width) t.horizontalScale = Math.round(100 * width / (px(a.bounds[2])-px(a.bounds[0])));
        position(a,x,y);
        return a;
    }
    function grad(name,x0,y0,x1,y1,hex,opacity) {
        var a = layer(name);
        a.opacity = opacity;
        var g = new ActionDescriptor();
        function point(k,x,y) {
            var p = new ActionDescriptor();
            p.putUnitDouble(c('Hrzn'),c('#Pxl'),x);
            p.putUnitDouble(c('Vrtc'),c('#Pxl'),y);
            g.putObject(c(k),c('Pnt '),p);
        }
        point('From',x0,y0);point('T   ',x1,y1);
        g.putEnumerated(c('Type'),c('GrdT'),c('Lnr '));
        g.putBoolean(c('Dthr'),true);g.putBoolean(c('UsMs'),true);
        var s=new ActionDescriptor(), colors=new ActionList(), alphas=new ActionList();
        s.putString(c('Nm  '),name);
        s.putEnumerated(c('GrdF'),c('GrdF'),c('CstS'));s.putDouble(c('Intr'),4096);
        for(var i=0;i<=1;i++) {
            var color = new ActionDescriptor(), stop = new ActionDescriptor(), alpha = new ActionDescriptor();
            color.putDouble(c('Rd  '),parseInt(hex.substr(0,2),16));
            color.putDouble(c('Grn '),parseInt(hex.substr(2,2),16));
            color.putDouble(c('Bl  '),parseInt(hex.substr(4,2),16));
            stop.putObject(c('Clr '), c('RGBC'), color);
            stop.putEnumerated(c('Type'),c('Clry'),c('UsrS'));
            stop.putInteger(c('Lctn'),4096*i); stop.putInteger(c('Mdpn'),50);
            colors.putObject(c('Clrt'),stop);
            alpha.putUnitDouble(c('Opct'),c('#Prc'),100*(1-i));
            alpha.putInteger(c('Lctn'),4096*i);alpha.putInteger(c('Mdpn'),50);
            alphas.putObject(c('TrnS'),alpha);
        }
        s.putList(c('Clrs'),colors);s.putList(c('Trns'),alphas);
        g.putObject(c('Grad'),c('Grdn'),s);
        executeAction(c('Grdn'),g,DialogModes.NO);
        return a;
    }
    function raw(values) {
        var settings=new ActionDescriptor();
        for (var k in values) {
            if(k==='Ex12'||k==='Temp'||k==='Tint') settings.putDouble(c(k),values[k]);
            else settings.putInteger(c(k),values[k]);
        }
        executeAction(sid('Adobe Camera Raw Filter'),settings,DialogModes.NO);
    }
    function mask(points,feather) {
        d.selection.select(points,SelectionType.REPLACE,feather || 0,true);
        var add=new ActionDescriptor(), ref=new ActionReference();
        add.putClass(c('Nw  '),c('Chnl'));
        ref.putEnumerated(c('Chnl'),c('Chnl'),c('Msk '));
        add.putReference(c('At  '),ref);
        add.putEnumerated(c('Usng'),c('UsrM'),c('RvlS'));
        executeAction(c('Mk  '),add,DialogModes.NO);
        d.selection.deselect();
    }
    function openCopy(src) {
        if(!src.exists) throw new Error('Missing capture '+src.fsName);
        // Photoshop reuses an open document. Refuse to crop or close an
        // existing source with unsaved user edits.
        for(var j=0;j<app.documents.length;j++) {
            var fileName=null;
            try { fileName=app.documents[j].fullName; } catch(ignored) {}
            if(fileName && fileName.fsName.toLowerCase()===src.fsName.toLowerCase())
                throw new Error('Close '+src.name+' before rendering');
        }
        return app.open(src);
    }
    function place(file,name,crop,x,y,width,textureOnly) {
        var src=new File(SOURCE+'/'+file);
        scratch=openCopy(src);
        if (crop) scratch.crop(crop);
        var original=scratch.activeLayer.duplicate(d,ElementPlacement.PLACEATBEGINNING);
        scratch.close(SaveOptions.DONOTSAVECHANGES);scratch=null;
        app.activeDocument=d;
        original.name='Original  /  '+file;
        original.visible=!!textureOnly;
        var a=textureOnly?original:original.duplicate();
        a.visible=true;d.activeLayer=a;
        a.name=name;
        var scale=100*width/(px(a.bounds[2])-px(a.bounds[0]));
        if(Math.abs(scale-100)>0.01) a.resize(scale,scale,AnchorPosition.MIDDLECENTER);
        position(a,x,y);
        return a;
    }
    function picture(file,name,crop,x,y,width) {
        var a=place(file,name,crop,x,y,width),race=file.indexOf('jpg')>=0;
        var grade=a.duplicate();d.activeLayer=grade;
        executeAction(sid('newPlacedLayer'),new ActionDescriptor(),DialogModes.NO);
        grade=d.activeLayer; grade.name='Camera Raw  /  '+name;
        if (race) {
            raw({Temp:13,Tint:-7,Ex12:0.09,Cr12:20,Hi12:-43,Sh12:14,Wh12:9,Bk12:-17,
                 Cl12:7,Vibr:17,Strt:-11,Dhze:7,HA_B:-14,SA_A:-26,SA_B:-17,SA_O:16,
                 LA_O:10,LA_B:-9,STSH:191,STSS:19,STHH:42,STHS:23});
        } else {
            raw({Temp:-6,Tint:8,Ex12:0.37,Cr12:9,Hi12:-61,Sh12:49,Wh12:11,Bk12:-7,
                 Cl12:13,Vibr:32,Strt:0,Dhze:6,HA_B:-8,HA_Y:-21,SA_O:23,SA_B:38,SA_Y:-17,
                 LA_B:21,LA_R:9,STSH:202,STSS:14,STHH:44,STHS:18});
        }
        var detail=a.duplicate(grade,ElementPlacement.PLACEBEFORE);d.activeLayer=detail;
        detail.name='Paso alto  /  chapa y asfalto';
        detail.applyHighPass(2.1);detail.blendMode=BlendMode.OVERLAY;detail.opacity=race?18:42;
        var wash=grad('Virado  /  azul petróleo',1240,830,1170,90,'005579',24);
        wash.blendMode=BlendMode.COLORBLEND;
        var glow=grad('Luz de sodio  /  ámbar',1200,40,1080,540,'F7AB47',51);
        glow.blendMode=BlendMode.SOFTLIGHT;
        // A narrow bloom pass derived solely from the frame's brightest pixels.
        var light=a.duplicate(glow,ElementPlacement.PLACEBEFORE);d.activeLayer=light;
        light.name='Difusión óptica  /  altas luces';light.adjustLevels(168,252,1,0,247);
        light.applyGaussianBlur(12);light.blendMode=BlendMode.SCREEN;light.opacity=52;
        if(!race) {
            var car=a.duplicate(light,ElementPlacement.PLACEBEFORE);d.activeLayer=car;
            car.name='Reserva local  /  cobalto y pilotos';
            car.adjustCurves([[0,0],[16,63],[55,116],[138,161],[255,246]]);
            car.blendMode=BlendMode.SCREEN;car.opacity=45;
            mask([[810,427],[1515,201],[1597,187],[1598,507],[1454,680],[991,562]],42);
        }
    }
    function atmosphere(name) {
        var car=name==='grid';
        // Second exposure from a different capture, with a hand-drawn diagonal mask.
        var alt=car ? place('nfsmw000.tga','Contraluz del garaje',[365,145,1105,633],-40,0,1090)
                    : place('xbox360-split-screen.jpg','Autopista  /  doble exposición',[11,7,508,270],-26,-4,1270);
        alt.desaturate(); alt.adjustLevels(25,180,1.15,0,210);
        alt.blendMode=BlendMode.SCREEN;alt.opacity=car?11:(name==='workshop'?10:17);
        mask([[0,0],[953,0],[724,321],[417,411],[0,479]],72);
        // Recover the game's original splattered menu edge as an ink separation.
        var edge=place('nfsmw001.tga','Tinta de Rockport  /  separación',[624,718,1114,880],0,0,878);
        edge.desaturate();edge.adjustLevels(31,159,1,0,190);edge.invert();
        edge.rotate(-77,AnchorPosition.MIDDLECENTER);
        position(edge,name==='workshop'?790:485,-47);
        edge.blendMode=BlendMode.SCREEN;edge.opacity=name==='workshop'?14:11;
        mask([[486,0],[986,0],[885,303],[766,642],[568,521]],79);
        var cast=grad('Pátina  /  sombras de la ciudad',216,0,841,515,'276564',52);
        cast.blendMode=BlendMode.COLORBLEND;
        var grit=layer('Grano fino  /  impresión');
        rect(0,0,W,H,'808080');grit.applyAddNoise(21,NoiseDistribution.GAUSSIAN,true);
        grit.blendMode=BlendMode.SOFTLIGHT;grit.opacity=21;
    }
    // M3 GTR grille, sampled from the left, middle and right bars.
    var grilleInk = ['EAF1F0', '14A0C0', 'E06335'];
    function stripes(x,y,size) {
        layer('Marcas de parrilla');
        for(var i=0;i<3;i++){
            var X=x+i*size*0.61;
            poly([[X,y+size],[X+size*.42,y],[X+size*.84,y],[X+size*.42,y+size]],grilleInk[i]);
        }
    }
    function marks() {
        layer('Corte de película  /  cruces de registro');
        for(var i=0;i<2;i++){var x=1476+40*i;rect(x,79,19,2,paper);rect(x+8,71,2,18,paper);}
        layer('Línea de pie');
        rect(80,855,1440,2,'39484B');rect(80,855,92,3,amber);
        for(var k=0;k<18;k++)rect(1127+23*k,855-(k%4===0?12:6),2,k%4===0?12:6,'576B6D');
    }
    function wordmark() {
        textLayer('Serie','NEED FOR SPEED','FranklinGothic-HeavyItalic',32,94,252,324,paper,false,95);
        textLayer('Título','MOST WANTED','Impact',132,73,296,638,paper,true,-12);
        var shade=grad('Cromo impreso',300,405,300,307,'799599',54);shade.grouped=true;
        textLayer('Edición','UNLIMITED','Impact',142,62,415,560,amber,true,6);
        var tint=grad('Óxido  /  degradado de tinta',295,522,256,401,'D95B22',85);tint.grouped=true;
        layer('Corte de velocidad  /  M3 GTR');
        for (var i=0;i<3;i++) {
            var x=617+24*i;
            poly([[x,526],[x+24,416],[x+39,416],[x+15,526]],grilleInk[i]);
        }
        // The noise stays inside the type. No texture was sourced externally.
        var type=d.artLayers.getByName('Edición'); d.activeLayer=type;
        var texture=layer('Trama de imprenta  /  recortada');
        rect(24,396,699,163,'808080');texture.applyAddNoise(38,NoiseDistribution.UNIFORM,true);
        texture.grouped=true;texture.blendMode=BlendMode.OVERLAY;texture.opacity=63;
        d.activeLayer=d.layers[0];
        var distress=place('nfsmw001.tga','Desgaste tipográfico  /  salpicaduras originales',[648,712,1064,881],40,257,676);
        distress.desaturate();distress.invert();distress.adjustLevels(15,35,1,15,255);
        distress.blendMode=BlendMode.MULTIPLY;distress.opacity=22;
        mask([[42,296],[723,296],[680,529],[49,529]],0);
    }
    function badge() {
        stripes(82,80,28);
        textLayer('Marca','MW   /   UNLIMITED','FranklinGothic-HeavyItalic',32,160,82,305,paper,false,35);
    }
    function save(name){
        var psd=new PhotoshopSaveOptions();psd.layers=true;psd.embedColorProfile=true;
        d.saveAs(new File(OUT+'/'+name+'.psd'),psd,true,Extension.LOWERCASE);
        var png=new PNGSaveOptions();png.compression=6;png.interlaced=false;
        d.saveAs(new File(OUT+'/'+name+'.png'),png,true,Extension.LOWERCASE);
        var preview=d.duplicate('Prueba',true);
        try {
            preview.resizeImage(UnitValue(800,'px'),null,72,ResampleMethod.BICUBICSHARPER);
            preview.saveAs(new File(SOURCE+'/'+name+'-check.png'),png,true,Extension.LOWERCASE);
        } finally {preview.close(SaveOptions.DONOTSAVECHANGES);}
    }
    // Editorial pages use the same darkroom tools as the wizard, with separate exports.
    function plate(file,name,crop,x,y,width,street) {
        var a=place(file,name,crop,x,y,width);
        executeAction(sid('newPlacedLayer'),new ActionDescriptor(),DialogModes.NO);
        a=d.activeLayer; a.name='Camera Raw  /  '+name;
        if(street) {
            raw({Temp:7,Tint:-3,Ex12:0.11,Cr12:13,Hi12:-38,Sh12:23,Wh12:9,Bk12:-13,
                Cl12:6,Vibr:14,Strt:-3,Dhze:4,HA_B:-8,SA_A:-13,SA_O:14,
                LA_Y:7,LA_B:-8,STSH:202,STSS:12,STHH:40,STHS:17});
        } else {
            raw({Temp:-6,Tint:6,Ex12:0.25,Cr12:9,Hi12:-47,Sh12:39,Wh12:10,Bk12:-10,
                Cl12:9,Vibr:22,Strt:-3,Dhze:5,HA_B:-10,HA_Y:-22,SA_O:11,SA_B:21,
                LA_B:17,STSH:195,STSS:11,STHH:38,STHS:15});
        }
        var detail=a.duplicate();d.activeLayer=detail;
        detail.rasterize(RasterizeType.ENTIRELAYER);
        detail.name='Enfoque local  /  '+name;
        detail.applyHighPass(street?0.7:1.2);detail.blendMode=BlendMode.OVERLAY;
        detail.opacity=street?22:33;
    }
    function legend(num,txt,x,y,w) {
        layer('Separador  /  '+txt); rect(x,y-12,w,1,'485B5E');rect(x,y-13,42,3,amber);
        layer('Folio de carrera  /  '+num);
        poly([[x,y+27],[x+6,y+1],[x+46,y],[x+42,y+26],[x+38,y+25],[x+32,y+28]],'D5BD78');
        textLayer('Índice',num,'Consolas-BoldItalic',24,x+9,y+6,28,'111412',false,-5);
        var note=textLayer('Pie',txt,'FranklinGothic-HeavyItalic',26,x+59,y+4,null,'F4F2EB',false,44);
        rub(note,'07090A',2);
    }
    function cover() {
        picture('nfsmw000.tga','Luz rasante  /  M3',[0,0,1920,755],-60,-3,1660);
        grad('Densidad  /  izquierda',366,365,835,472,black,100);
        grad('Densidad  /  impresión',490,328,762,413,black,82);
        grad('Fundido',767,649,801,500,black,88);
        atmosphere('cover');
        stripes(84,83,25);
        textLayer('Serie y plataforma','2005    /    PC','Consolas-BoldItalic',27,157,86,196,paper,false,80);
        headers(64,177,.96);
        layer('Muescas  /  negativo');rect(78,583,1442,2,'667171');rect(78,582,111,4,amber);
        for(var i=0;i<20;i++) rect(1134+20*i,583-(i%5?7:14),2,i%5?7:14,'B4BDAE');
        textLayer('Edición y versión','STANDARD EDITION    /    1.1.1','FranklinGothic-HeavyItalic',24,81,606,390,paper,false,80);
    }
    // Clip the texture to the ink without flattening the lettering.
    function wear(src,amount) {
        var b=src.bounds,l=px(b[0]),t=px(b[1]),r=px(b[2]),bt=px(b[3]);
        var w=Math.max(r-l,(bt-t)*3.2);
        var sand=place('nfsmw000.tga','Desgaste  /  '+src.name,[750,738,1274,903],l-1,t-1,w+5,true);
        sand.desaturate();sand.applyHighPass(2.4);
        sand.adjustLevels(66,127,1.25,0,255);
        sand.blendMode=BlendMode.MULTIPLY;sand.opacity=amount;
        sand.move(src,ElementPlacement.PLACEBEFORE);sand.grouped=true;
        d.activeLayer=d.layers[0];
    }
    function rub(src,stroke,offset) {
        var back=src.duplicate(src,ElementPlacement.PLACEAFTER);
        back.name='Contratinta  /  '+src.name;
        back.textItem.color=rgb(stroke);back.translate(-offset,offset);
        d.activeLayer=d.layers[0];
    }
    // The width of each mark changes along its centreline, like a broad
    // marker turning over the paper. Points are [x, y, nib width].
    function signature(x,y,size,tilt,ink,disc) {
        var a=layer((disc?'DISCX':'Most Wanted')+'  /  trazo de rotulador');
        function point(u,v){return [x+u*size,y+(v-u*tilt)*size];}
        function mark(nodes) {
            var path=[],out=[],back=[],k,j,t;
            for(k=0;k<nodes.length-1;k++) {
                var p=nodes[Math.max(0,k-1)],q=nodes[k],r=nodes[k+1],s=nodes[Math.min(nodes.length-1,k+2)];
                for(j=0;j<10;j++) {
                    t=j/10;var z=[];
                    for(var h=0;h<3;h++)
                        z[h]=q[h]+0.5*t*(r[h]-p[h]+t*(2*p[h]-5*q[h]+4*r[h]-s[h]+t*(3*(q[h]-r[h])+s[h]-p[h])));
                    path.push(z);
                }
            }
            path.push(nodes[nodes.length-1]);
            for(k=0;k<path.length;k++) {
                var l=path[Math.max(0,k-1)],m=path[k],n=path[Math.min(path.length-1,k+1)];
                var dx=n[0]-l[0],dy=n[1]-l[1],f=m[2]*0.5/Math.max(0.001,Math.sqrt(dx*dx+dy*dy));
                out.push(point(m[0]-dy*f,m[1]+dx*f));back.unshift(point(m[0]+dy*f,m[1]-dx*f));
            }
            poly(out.concat(back),ink);
        }
        if(disc) {
            mark([[9,17,22],[17,59,20],[10,100,12]]);
            mark([[-9,25,3],[29,20,16],[66,36,16],[78,59,19],[43,87,13],[0,99,4]]);
            mark([[91,53,18],[86,93,14],[100,87,2]]);
            mark([[90,35,13],[101,23,17]]);
            mark([[191,16,1],[149,27,14],[112,52,19],[126,63,9],[195,68,9],[161,97,16],[106,111,3]]);
            mark([[266,31,2],[245,29,14],[211,60,18],[212,84,16],[249,86,15],[282,80,2]]);
            mark([[264,19,22],[292,66,19],[319,94,13],[344,107,1]]);
            mark([[345,14,6],[302,49,14],[260,104,21],[244,130,0]]);
            mark([[8,139,1],[110,123,10],[220,116,13],[323,119,2]]);
            return a;
        }
        // M and the loop of the O.
        mark([[5,101,5],[8,58,19],[8,35,18],[39,74,17],[59,4,20],[66,61,19],[88,104,12],[122,125,0]]);
        mark([[119,41,2],[93,45,12],[87,74,17],[106,91,14],[128,77,16],[123,48,16],[106,30,3]]);
        // A sweeping S descends below the line into the cross stroke.
        mark([[216,16,2],[186,25,13],[147,51,19],[139,67,11],[175,66,12],[225,67,12],[248,81,13],[228,111,19],[174,135,4]]);
        mark([[189,136,8],[157,148,4],[210,125,2]]);
        mark([[209,33,4],[241,32,12],[305,24,16],[329,22,0]]);
        mark([[249,13,21],[262,56,21],[293,90,14],[310,79,1]]);
        // Connected W, then the low A and N.
        mark([[332,42,18],[332,78,19],[349,94,11],[375,58,14],[392,88,15],[412,99,13],[418,57,19],[408,14,5]]);
        mark([[424,108,5],[450,49,19],[455,20,14],[486,69,20],[508,92,3]]);
        mark([[425,83,3],[464,70,12],[491,68,1]]);
        mark([[512,98,10],[518,65,20],[506,30,17],[540,52,19],[580,85,14],[576,49,17],[587,0,4]]);
        // The last three letters share the top stroke.
        mark([[584,39,12],[629,34,13],[702,24,12],[731,18,0]]);
        mark([[625,4,20],[617,60,22],[626,104,3]]);
        mark([[656,37,15],[662,67,19],[659,97,14],[684,88,15],[722,89,3]]);
        mark([[669,65,10],[703,55,12],[725,46,1]]);
        mark([[735,5,18],[745,62,23],[744,96,15]]);
        mark([[722,15,3],[748,16,13],[788,34,17],[809,63,15],[778,82,14],[715,104,2]]);
        mark([[795,16,2],[820,19,10],[842,32,6]]);
        mark([[802,33,2],[831,46,9]]);
        return a;
    }
    function underprint(src,radius) {
        // Grow the real alpha of the type, avoiding a rectangular plaque.
        d.activeLayer=src;
        var desc=new ActionDescriptor(),ref=new ActionReference(),from=new ActionReference();
        ref.putProperty(c('Chnl'),c('fsel'));desc.putReference(c('null'),ref);
        from.putEnumerated(c('Chnl'),c('Chnl'),c('Trsp'));desc.putReference(c('T   '),from);
        executeAction(c('setd'),desc,DialogModes.NO);
        d.selection.expand(Math.max(1,Math.round(radius)));
        var shadow=layer('Contratinta  /  '+src.name);
        d.selection.fill(rgb('090B0B'),ColorBlendMode.NORMAL,100);d.selection.deselect();
        shadow.move(src,ElementPlacement.PLACEAFTER);
        d.activeLayer=src;
    }
    // Keep editorial frames in the horizontal GitHub format.
    function headers(x,y,scale) {
        var small=textLayer('Serie','NEED FOR SPEED','FranklinGothic-HeavyItalic',47*scale,
                    x+77*scale,y+8*scale,494*scale,'F6F5EB',false,45);
        small.rotate(-7.5,AnchorPosition.MIDDLECENTER);underprint(small,12*scale);
        var s=signature(x+8*scale,y+85*scale,.80*scale,.138,'FAF9F3');
        underprint(s,15*scale);wear(s,32);
        tag(x+105*scale,y+207*scale,1.01*scale);
    }
    // Slanted chisel lettering drawn for this edition. Coordinates are in pen units.
    function tag(x,y,scale,original) {
        var a=layer('UNLIMITED  /  lettering de punta plana');
        function draw(p) {
            var v=[];
            for(var k=0;k<p.length;k+=2){
                v.push([x+(p[k]+(100-p[k+1])*0.29)*scale,y+(p[k+1]-p[k]*0.094)*scale]);
            }
            poly(v,original?'FAC159':'F3F2EA');
        }
        draw([-16,10,27,-9,21,73,25,82,42,72,44,8,62,2,59,96,41,104,41,90,17,105,1,89,4,9]);
        draw([66,12,84,5,105,56,103,-3,121,-8,123,100,104,105,84,49,85,98,65,111]);
        draw([127,13,150,2,145,86,190,73,175,100,126,105]);
        draw([182,16,202,6,199,70,180,74]);
        draw([182,1,200,-16,207,-1,189,9]);
        draw([207,10,229,-1,242,51,267,5,285,0,279,102,257,111,262,45,236,88,224,43,225,97,204,104]);
        draw([292,22,311,12,306,102,286,108]);
        draw([289,10,304,-10,319,0,302,13]);
        draw([307,-3,405,-9,376,12,357,13,356,110,333,121,337,15,311,17]);
        draw([364,19,420,4,411,27,384,33,383,49,412,39,403,59,382,66,382,82,421,74,408,99,361,105]);
        draw([421,10,443,0,441,94,421,108]);
        draw([413,4,450,-4,476,2,490,16,492,36,483,65,454,93,415,112,416,92,450,72,467,51,471,29,457,15,425,24]);
        // The return stroke deliberately cuts underneath the letterforms.
        draw([-40,147,53,117,137,111,293,112,460,101,515,109,410,115,301,128,155,125,71,130]);
        draw([-16,156,125,128,208,133,116,136]);
        draw([268,141,379,121,462,118,394,128]);
        draw([410,115,427,117,382,140]);
        draw([53,112,62,113,40,121]);
        draw([486,4,522,-9,495,15]);
        draw([489,25,533,4,493,34]);
        var cast=a.duplicate(a,ElementPlacement.PLACEAFTER);d.activeLayer=cast;
        cast.name='Sombra de registro';
        cast.adjustLevels(0,255,1,0,15);cast.translate(-5,7);
        d.activeLayer=a;
        if (!original) { underprint(a,11*scale);wear(a,45); return; }
        var orange=grad('Tinta  /  ámbar y naranja',x+200,y+145*scale,x+189,y+4,'DD5C1F',89);
        orange.grouped=true;
        var texture=place('nfsmw001.tga','Serigrafía  /  reserva de tinta',[711,738,1157,898],x-42,y-54,600*scale);
        texture.invert();texture.desaturate();texture.adjustLevels(20,115,1,5,255);
        texture.blendMode=BlendMode.MULTIPLY;texture.opacity=34;texture.grouped=true;
    }
    // Take a merged copy of a graded PSD. Never flatten the saved master.
    function street(n,crop,x,y,width) {
        var path=new File(OUT+'/'+streets[n]+'.psd');
        if(!path.exists) throw new Error('Render '+streets[n]+' first');
        scratch=openCopy(path);scratch.flatten();
        if(crop) scratch.crop(crop);
        var a=scratch.activeLayer.duplicate(d,ElementPlacement.PLACEATBEGINNING);
        scratch.close(SaveOptions.DONOTSAVECHANGES);scratch=null;
        app.activeDocument=d;d.activeLayer=a;
        a.name='Positivo  /  '+streets[n];
        executeAction(sid('newPlacedLayer'),new ActionDescriptor(),DialogModes.NO);
        a=d.activeLayer;
        var scale=100*width/(px(a.bounds[2])-px(a.bounds[0]));
        a.resize(scale,scale,AnchorPosition.MIDDLECENTER);position(a,x,y);
        return a;
    }
    function grain(level) {
        var grit=layer('Trama fotográfica  /  plata');
        rect(0,0,W,H,'808080');grit.applyAddNoise(19,NoiseDistribution.GAUSSIAN,true);
        grit.blendMode=BlendMode.SOFTLIGHT;grit.opacity=level;
    }
    function printEdge(x,y,width,angle,strength,negative,textureOnly) {
        var a=place('nfsmw001.tga','Negativo del menú  /  asfalto y aerosol',[697,695,1373,878],x,y,width,textureOnly);
        a.desaturate();a.adjustLevels(25,155,1,0,255);
        if(negative)a.invert();
        a.rotate(angle,AnchorPosition.MIDDLECENTER);
        position(a,x,y);a.opacity=strength;
        a.blendMode=negative?BlendMode.SCREEN:BlendMode.MULTIPLY;
        return a;
    }
    function launch() {
        // Place the garage shot at 2.05x the 800 px sketch. Match the
        // expressway horizon to the line through the two contact patches.
        var road=street(3,[0,167,1414,1000],-80,-100,1840);
        road.rotate(-8.7,AnchorPosition.MIDDLECENTER);
        road.opacity=93;
        var skyline=street(0,[180,171,1432,798],-167,-114,1290);
        skyline.rotate(-8.7,AnchorPosition.MIDDLECENTER);
        skyline.blendMode=BlendMode.LUMINOSITY;skyline.opacity=83;
        mask([[0,0],[1097,0],[954,313],[367,511],[0,461]],40);
        var day=grad('Ráfaga de sol  /  contraluz',991,242,912,0,'F6D88B',61);
        day.blendMode=BlendMode.SCREEN;
        mask([[382,0],[1400,0],[1347,394],[595,461]],104);
        var coupe=place('nfsmw000.tga','M3  /  recorte en tres cuartos',[0,0,1920,892],-40,0,1640);
        executeAction(sid('newPlacedLayer'),new ActionDescriptor(),DialogModes.NO);
        coupe=d.activeLayer;coupe.name='Chapa y reflejos  /  Camera Raw';
        raw({Temp:-9,Tint:8,Ex12:0.45,Cr12:12,Hi12:-64,Sh12:55,Wh12:7,Bk12:-9,
             Cl12:15,Vibr:34,Dhze:6,HA_B:-8,SA_B:34,SA_O:19,LA_B:22,STSH:206,STSS:17,STHH:40,STHS:17});
        var path=[[0,738],[822,524],[837,512],[840,488],[848,476],[859,471],[903,452],
            [937,424],[949,407],[926,404],[920,395],[923,385],[940,372],[955,368],
            [964,370],[996,313],[1040,244],[1068,216],[1114,186],[1159,162],
            [1226,130],[1316,96],[1414,61],[1514,29],[1668,0],[1809,0],[1920,0],
            [1920,892],[0,892]];
        for(var j=0;j<path.length;j++)path[j]=[path[j][0]*1640/1920-40,path[j][1]*1640/1920];
        mask(path,0.7);
        var lift=grad('Luz de borde  /  cobalto',1184,115,1151,584,'18608B',32);
        lift.blendMode=BlendMode.SOFTLIGHT;lift.grouped=true;
        var glint=place('nfsmw000.tga','Reserva de reflejos y rueda',[0,0,1920,892],-40,0,1640);
        glint.adjustCurves([[0,0],[22,57],[69,119],[148,158],[255,235]]);
        glint.blendMode=BlendMode.SCREEN;glint.opacity=48;
        mask([[714,375],[1098,183],[1563,59],[1598,442],[1360,572],[987,578],[727,526]],26);
        var light=glint.duplicate();d.activeLayer=light;light.name='Reflejo de la aleta  /  difusión';
        light.adjustLevels(179,247,1,0,255);light.applyGaussianBlur(13);light.opacity=55;
        grad('Negro de humo',156,431,760,526,'081116',98);
        grad('Fuga de la rueda',752,734,730,557,'0A1012',91);
        var footer=grad('Reserva de lectura',236,697,232,537,'051014',88);
        mask([[0,487],[679,470],[719,729],[0,729]],46);
        var dark=printEdge(-87,65,831,-8,85,false);
        mask([[0,76],[530,70],[700,104],[704,314],[483,552],[0,522]],45);
        var ink=printEdge(-77,246,886,173,91,false);
        mask([[0,228],[562,161],[693,480],[584,603],[0,618]],49);
        grain(35);
        headers(69,124,1);
        stripes(82,593,28);
        textLayer('Edición','STANDARD EDITION','FranklinGothic-HeavyItalic',33,158,594,321,paper,false,54);
        textLayer('Versión','1.1.1','Consolas-BoldItalic',33,506,595,99,'DAC488',false,80);
        layer('Marcas de registro');rect(79,647,516,2,'7A8580');rect(79,646,76,4,amber);
        for(var i=0;i<20;i++) rect(306+15*i,647-(i%5?6:12),2,i%5?6:12,'B4BDAE');
    }
    function localRace() {
        var crops=[[531,6,1028,271],[11,310,508,575],[531,310,1028,575]];
        for(var i=0;i<3;i++) {
            var x=17+511*i;
            plate('xbox360-split-screen.jpg','Parrilla  /  '+(i+2)+'P',crops[i],x,16,497,true);
            legend('0'+(i+2),['TWO PLAYERS','THREE PLAYERS','FOUR PLAYERS'][i],x,313,497);
        }
    }
    function garages() {
        var titles=['QUICK RACE','SAFEHOUSE','CUSTOMIZATION','BACK ROOM','DEALERSHIP'];
        for(var i=0;i<5;i++) {
            var sx=(i%3)*350,sy=i<3?0:245,x=14+i*298;
            plate('xbox360-garages.jpg',titles[i],[sx,sy,sx+284,sy+213],x,13,284,false);
            legend('0'+(i+1),titles[i],x,256,284);
        }
    }
    function discx() {
        plate('nfsmw001.tga','DISCX  /  menú original',[515,659,1918,1198],0,0,1403,false);
        grad('Sombra rasante',227,220,622,370,black,97);
        grad('Tinta',90,270,552,322,black,87);
        stripes(68,105,28);
        textLayer('Canal','AUDIO','FranklinGothic-HeavyItalic',28,146,109,137,paper,false,90);
        var disc=signature(68,199,1.27,.152,'F6F4EB',true);
        underprint(disc,14);wear(disc,40);
        var caption=textLayer('Leyenda','IN-GAME MUSIC','FranklinGothic-HeavyItalic',34,68,393,336,'DAC990',false,90);
        underprint(caption,8);
    }
    var streets=['downtown','overpass','airfield','traffic','flash','coldfront','escape'];
    // Each row controls exposure, temperature, tint, highlights, shadows, haze,
    // shadow hue, highlight hue and the strength of the local bodywork lift.
    var grades=[
        [0.13,-7,9,-48,39,8,194,40,27],
        [0.20,-6,11,-60,37,9,189,45,29],
        [0.03,-8,8,-61,46,8,209,41,38],
        [0.03,-4,10,-52,37,9,196,38,29],
        [-0.41,-4,5,-88,22,12,218,35,14],
        [0.21,7,5,-54,42,7,204,39,26],
        [0.17,-6,10,-59,50,8,196,40,41]
    ];
    function raceFrame(n) {
        var g=grades[n], file='drive-0'+(n+1)+'.png';
        var full=place(file,'Placa  /  '+streets[n],null,0,0,W);
        var smart=full.duplicate();d.activeLayer=smart;
        executeAction(sid('newPlacedLayer'),new ActionDescriptor(),DialogModes.NO);
        smart=d.activeLayer;smart.name='Camera Raw  /  '+streets[n];
        raw({Temp:g[1],Tint:g[2],Ex12:g[0],Cr12:11,Hi12:g[3],Sh12:g[4],Wh12:n===4?-48:7,Bk12:-12,
            Cl12:12,Vibr:n===4?12:19,Strt:-4,Dhze:g[5],HA_B:-6,HA_Y:-18,SA_Y:-14,SA_O:13,SA_B:9,
            SA_G:-18,LA_O:10,LA_Y:6,LA_B:6,STSH:g[6],STSS:15,STHH:g[7],STHS:18});
        var asphalt=grad('Calzada  /  luz lateral',1399,1135,1036,531,n===5?'376F8A':'CA7A35',23);
        asphalt.blendMode=BlendMode.SOFTLIGHT;
        var sky=grad('Cielo  /  densidad parcial',923,0,937,544,n===5?'12283F':'15434C',n===5?26:37);
        sky.blendMode=BlendMode.MULTIPLY;
        var edge=grad('Contraluz izquierdo',0,514,614,439,'071317',28);
        edge.blendMode=BlendMode.MULTIPLY;
        var right=grad('Contraluz derecho',1920,480,1275,457,'071317',28);
        right.blendMode=BlendMode.MULTIPLY;
        var car=full.duplicate(right,ElementPlacement.PLACEBEFORE);d.activeLayer=car;
        car.name='Reserva local  /  Lancer y alerón';
        car.adjustCurves([[0,0],[19,48],[65,103],[140,169],[255,241]]);
        car.blendMode=BlendMode.SCREEN;car.opacity=g[8];
        mask([[789,918],[825,700],[905,640],[1060,643],[1130,704],[1184,917],[1136,949],[824,958]],18);
        var detail=full.duplicate(car,ElementPlacement.PLACEBEFORE);d.activeLayer=detail;
        detail.name='Paso alto  /  silueta, asfalto y líneas de fuga';
        detail.applyHighPass(1.4);detail.blendMode=BlendMode.OVERLAY;detail.opacity=49;
        mask([[449,914],[647,608],[402,301],[1280,198],[1291,517],[1442,1051],[1240,1186],[457,1177]],24);
        var city=full.duplicate(detail,ElementPlacement.PLACEBEFORE);d.activeLayer=city;
        city.name='Microcontraste  /  perfil urbano';
        city.applyHighPass(3.5);city.blendMode=BlendMode.SOFTLIGHT;city.opacity=57;
        mask([[279,407],[700,181],[1352,185],[1580,482],[1306,612],[474,649]],39);
        var hud=full.duplicate(city,ElementPlacement.PLACEBEFORE);d.activeLayer=hud;
        hud.name='Reserva del HUD  /  agujas, mapa y lectura';hud.opacity=90;
        mask([[0,688],[460,697],[469,953],[675,958],[678,936],[1256,937],[1259,1104],[1420,1101],
              [1415,719],[1920,711],[1920,1200],[0,1200]],13);
    }
    function drive(name) {
        var n=0;
        while(streets[n]!==name) n++;
        if(n!==4) { raceFrame(n); return; }
        // The white flash has clipped channels. Keep the real flash, vehicle and
        // police car within a feathered exposure from the next chase frame.
        raceFrame(5);
        // Clean the other frame's wing and antenna with adjacent asphalt.
        // Use the same graded road so colour and grain stay continuous.
        var patch=street(5,null,-85,0,W);
        patch.name='Asfalto lateral  /  alerón derecho';
        mask([[1047,668],[1106,690],[1148,691],[1158,763],[1107,798],[1081,724]],7);
        var aerial=street(5,null,171,0,W);
        aerial.name='Asfalto  /  antena';
        mask([[956,626],[978,629],[977,654],[1042,657],[1052,687],[917,686],[906,662],[960,657]],4);
        var left=street(5,null,48,0,W);
        left.name='Asfalto  /  retrovisor izquierdo';
        mask([[834,678],[859,676],[894,661],[866,707],[861,729],[856,758],[835,761],[829,737],[853,724],[857,699]],3);
        var key=place('drive-05.png','Exposición de la patrulla',null,0,0,W);
        executeAction(sid('newPlacedLayer'),new ActionDescriptor(),DialogModes.NO);
        key=d.activeLayer;key.name='Camera Raw  /  flash, recorte de luces';
        raw({Temp:-5,Tint:6,Ex12:-0.19,Cr12:14,Hi12:-84,Sh12:18,Wh12:-31,Bk12:-21,Cl12:16,Vibr:23,
             Dhze:8,STSH:210,STSS:15,STHH:39,STHS:12});
        var beacon=key.duplicate();
        d.activeLayer=beacon;beacon.name='Patrulla  /  matrícula y destellos';
        mask([[1020,615],[1026,603],[1037,597],[1053,599],[1059,616],[1059,630],[1021,630]],2);
        d.activeLayer=key;
        // Trace the bodywork in detail coordinates. Preserve the gap under the wing.
        function local(points) {
            for(var i=0;i<points.length;i++) {points[i][0]+=736;points[i][1]+=537;}
            return points;
        }
        var body=local([[86,385],[86,284],[93,251],[111,236],[112,198],[120,197],[124,190],[127,179],
            [147,138],[159,132],[237,132],[242,127],[243,132],[293,131],[309,141],[347,193],
            [387,192],[390,186],[403,187],[403,234],[395,239],[391,210],[357,210],[386,242],
            [404,255],[415,309],[411,397],[365,405],[215,416],[118,411],[90,400]]);
        mask(body,1.6);
        d.activeLayer=beacon;
        var white=place('drive-05.png','Reflejo anamórfico  /  patrulla',[0,0,1920,1200],0,0,W);
        white.blendMode=BlendMode.SCREEN;white.opacity=49;white.applyMotionBlur(0,82);
        mask([[537,644],[973,606],[1289,580],[1537,598],[1253,621],[942,647]],13);
        var outer=grad('Exposición fría  /  relámpago',823,545,806,900,'618CC0',28);
        outer.blendMode=BlendMode.COLORBLEND;
        mask([[428,368],[1166,305],[1348,661],[1168,936],[799,955],[597,804]],71);
    }
    function cut(x,lean) {
        // Two inks and a ripped print edge, along a common vanishing line.
        layer('Separación de papel');
        poly([[x-9,0],[x+7,0],[x-lean+7,H],[x-lean-9,H]],'0A1112');
        poly([[x-4,0],[x+2,0],[x-lean+2,H],[x-lean-4,H]],paper);
        poly([[x+2,0],[x+7,0],[x-lean*.43+3,H*.43]],amber);
        var start=x-lean;
        var scratch=printEdge(start-80,-34,H*1.09,-90+Math.atan(lean/H)*180/Math.PI,78,false);
        mask([[x-29,0],[x+19,0],[start+27,H],[start-30,H]],4);
        layer('Desgarro del lomo');
        poly([[x+6,0],[x+11,0],[x-lean*.75+6,H*.75]],'111516');
        poly([[start-13,H],[start-8,H],[start+lean*.35-9,H*.65]],amber);
    }
    function skyline() {
        var crane=street(0,[401,166,1127,655],-73,-8,968);
        crane.rasterize(RasterizeType.ENTIRELAYER);
        crane.desaturate();crane.adjustLevels(16,224,1.16,0,241);
        var sand=grad('Impresión  /  sepia',427,565,405,21,'E8A739',63);
        sand.blendMode=BlendMode.COLORBLEND;
        var bridge=street(1,[362,160,1421,1080],297,-39,887);
        mask([[548,0],[1187,0],[1038,H],[388,H]],0);
        var curve=street(2,[660,395,1320,1069],928,-6,718);
        mask([[1160,0],[1600,0],[1600,H],[1000,H]],0);
        var brake=grad('Contraste de pilotos',1295,537,1307,228,'B73C1B',23);
        brake.blendMode=BlendMode.SOFTLIGHT;
        mask([[1085,295],[1599,0],[1599,H],[1027,H]],8);
        grad('Copia de contacto',705,H,705,H-130,'081011',96);
        cut(548,160);cut(1160,160);
        legend('01','DOWNTOWN',44,566,284);
        legend('02','OVERPASS',470,566,380);
        legend('03','APPROACH',1092,566,378);
        grain(26);
    }
    function pursuit() {
        // Tight centre on the real police flash, with an instrument insert
        // on the right and a wide, cooler approach on the left.
        var chase=street(5,[418,325,1314,949],-210,-9,918);
        var glare=street(4,[684,510,1276,960],375,-2,840);
        mask([[578,0],[1208,0],[1071,H],[401,H]],0);
        var smoke=grad('Densidad de transición',449,86,813,181,'001524',42);
        smoke.blendMode=BlendMode.MULTIPLY;
        var dial=street(6,[1345,673,1854,1166],952,-5,671);
        mask([[1146,0],[W,0],[W,H],[969,H]],0);
        var cyan=grad('Cian de relojería',1237,588,1319,44,'085578',45);
        cyan.blendMode=BlendMode.SOFTLIGHT;
        mask([[1146,0],[W,0],[W,H],[969,H]],0);
        cut(578,177);cut(1146,177);
        grad('Solapa  /  tinta negra',134,14,230,281,'071119',87);
        var slash=printEdge(-106,-41,660,-8,80,false);
        mask([[0,0],[535,0],[426,200],[0,235]],19);
        stripes(44,50,26);
        textLayer('Código','ROCKPORT','FranklinGothic-HeavyItalic',29,112,49,218,paper,false,114);
        var t=textLayer('Secuencia','PURSUIT','Impact',97,36,92,387,'F4F3EB',true,12);
        t.rotate(-4,AnchorPosition.MIDDLECENTER);
        underprint(t,10);wear(t,63);
        layer('Rastro de rotulador');
        poly([[22,205],[130,177],[277,167],[423,166],[330,173],[156,184]],'F3EFDE');
        poly([[32,214],[146,184],[207,181]],'D6C68A');
        grain(23);
    }
    // Colour proofs in the same PSD. Change only clipped inks over the
    // original title and type. All photography and lettering stay in place.
    function inkComp(names,palettes) {
        var layers=[], sources=[];
        for(var k=0;k<names.length;k++) sources.push(d.artLayers.getByName(names[k]));
        for(var p=0;p<palettes.length;p++) {
            var col=palettes[p], inks=[];
            for(var i=0;i<names.length;i++) {
                var src=sources[i],a=src.duplicate(src,ElementPlacement.PLACEAFTER);
                d.activeLayer=a;
                a.name=col[0]+'  /  '+names[i];
                if (a.kind===LayerKind.TEXT) a.textItem.color=rgb(col[i+1]);
                else {
                    a.visible=true;
                    d.selection.selectAll();
                    d.selection.fill(rgb(col[i+1]),ColorBlendMode.NORMAL,100,true);
                    d.selection.deselect();
                }
                inks.push(a);
            }
            layers.push(inks);
        }
        // Record the entire stack, including hidden alternatives.
        // Pigment breaks come from the menu. Each treatment is clipped
        // to one alternate only. The original colours remain available.
        wear(layers[0][0],62);
        wear(layers[0][1],61);
        wear(layers[2][1],45);
        var warmth=d.artLayers.getByName('Tinta  /  ámbar y naranja');
        var silver=d.artLayers.getByName('Plata vieja');
        if(!warmth.grouped) warmth.grouped=true;
        if(!silver.grouped) silver.grouped=true;
        function state(index) {
            warmth.visible=(index===-1);silver.visible=(index===-1);
            for(var p=0;p<layers.length;p++){
                for(var j=0;j<layers[p].length;j++) layers[p][j].visible=(p===index);
            }
            for(var v=0;v<sources.length;v++) d.artLayers.getByName(names[v]).visible=(index===-1);
        }
        state(-1);
        d.layerComps.add('00  /  Original','Colores de referencia',false,false,true);
        for(var n=0;n<layers.length;n++){
            state(n);
            d.layerComps.add(palettes[n][0],'Solo tintas tipográficas',false,false,true);
        }
        state(0);
        d.activeLayer=d.layers[0];
    }
    function dispatchInks(){
        inkComp(['UNLIMITED  /  lettering de punta plana','Parche','Edición','Paquete','Marca'],[
            ['01  /  Cal y asfalto','F3F2EA','B8B6AA','E7D497','EFEFE7','EAE9DD'],
            ['02  /  Acero frío','EBEFED','9DAFB3','E1E3DA','C1CBCA','DCE4E2'],
            ['03  /  Ocre de señal','F8F6E9','C6AA61','E6E3D5','DDDACC','E3D9BC']
        ]);
    }
    // Hand-built oblique capitals. The small connecting word shares the
    // baseline of the two big words but leaves room for the ink rules.
    function seriesMark(x,y,k) {
        var a=layer('Need for Speed  /  letras de carrera');
        var glyphs={
            N:[0,50,0,0,15,0,31,34,31,0,39,0,39,50,25,50,8,16,8,50],
            E:[0,0,39,0,34,7,13,7,13,20,35,20,30,27,13,27,13,42,41,42,33,50,0,50],
            D:[0,0,32,0,39,6,39,42,30,50,0,50,0,43,23,43,26,40,26,9,23,7,13,7,13,44,0,44],
            F:[0,0,39,0,33,8,13,8,13,22,35,22,30,29,13,29,13,50,0,50],
            O:[0,8,8,0,34,0,40,6,40,43,33,50,6,50,0,44,0,37,13,37,17,43,24,43,27,40,27,10,24,7,17,7,13,10,13,38,0,38],
            R:[0,50,0,0,33,0,40,6,40,23,32,29,41,50,27,50,20,30,12,30,12,23,25,23,27,20,27,9,23,7,13,7,13,50],
            S:[43,0,36,7,17,7,13,10,13,17,17,20,34,20,40,26,40,42,30,50,-5,50,1,43,23,43,27,40,27,31,23,28,6,28,0,22,0,8,10,0],
            P:[0,50,0,0,34,0,40,6,40,24,32,31,11,31,11,24,24,24,27,21,27,9,23,7,13,7,13,50]
        };
        function point(u,v) {return [x+k*(u+(50-v)*.34), y+k*(v-.16*u)];}
        function str(s,u,v,z) {
            for(var i=0;i<s.length;i++) {
                var q=glyphs[s.charAt(i)],p=[];
                for(var j=0;j<q.length;j+=2) p.push(point(u+q[j]*z,v+q[j+1]*z));
                poly(p,'FCFBF2');u+=48*z;
            }
        }
        str('NEED',0,0,1);str('FOR',198,9,.62);str('SPEED',296,0,1);
        poly([point(195,1),point(288,1),point(283,5),point(195,5)],'F8F7EA');
        poly([point(186,45),point(302,45),point(291,49),point(186,49)],'FCFBF2');
        underprint(a,11);wear(a,25);
    }
    function paperLogo() {
        // Draw the background as one brush pass. Finer strokes overshoot
        // the body of the mark at different lengths.
        layer('Pintura  /  negro de humo');
        poly([[33,259],[71,219],[94,225],[113,159],[169,149],[196,146],[269,136],
              [339,113],[555,89],[581,69],[691,53],[704,89],[778,79],[796,111],
              [787,158],[745,155],[672,182],[645,214],[562,213],[514,233],
              [391,238],[353,264],[292,265],[163,290],[105,315],[93,276]],'080B0B');
        poly([[53,201],[120,176],[376,120],[245,158]],'0B0D0B');
        poly([[12,289],[131,244],[623,178],[639,195],[430,243],[173,259]],'090A09');
        poly([[625,165],[636,166],[631,252],[628,256]],'0B0C0A');
        poly([[669,151],[679,151],[673,216]],'090B0B');
        poly([[175,261],[184,254],[180,346]],'070908');
        seriesMark(120,155,1.03);
        var t=signature(60,218,.861,.161,'FAF9F4');
        underprint(t,13);wear(t,33);
        tag(123,327,.96);
    }
    function flare(x,y,rx,ry,color,opacity) {
        var a=layer('Contraluz  /  '+color);
        var pts=[];
        for(var k=0;k<48;k++){
            var phi=2*Math.PI*k/48;
            pts.push([x+rx*Math.cos(phi),y+ry*Math.sin(phi)]);
        }
        poly(pts,color);
        a.applyGaussianBlur(Math.max(1,ry*.77));a.blendMode=BlendMode.SCREEN;a.opacity=opacity;
        return a;
    }
    function rockport() {
        // One continuous garage exposure carries the car, rims, tyre contact,
        // shadows and road. Keep its complete original in the document.
        var car=place('nfsmw000.tga','Garaje completo  /  M3 GTR',null,-64,-4,1664);
        var base=car.duplicate();d.activeLayer=base;
        executeAction(sid('newPlacedLayer'),new ActionDescriptor(),DialogModes.NO);
        base=d.activeLayer;base.name='Camera Raw  /  plata, asfalto y cobalto';
        raw({Temp:-10,Tint:9,Ex12:.52,Cr12:14,Hi12:-63,Sh12:61,Wh12:18,Bk12:-11,
             Cl12:15,Vibr:18,Strt:-15,Dhze:8,HA_B:-18,HA_Y:-7,SA_Y:-26,SA_B:39,
             SA_R:15,LA_B:34,LA_R:11,STSH:193,STSS:13,STHH:46,STHS:10});
        var surface=car.duplicate(base,ElementPlacement.PLACEBEFORE);d.activeLayer=surface;
        surface.name='Plata  /  reserva de medios tonos';
        surface.adjustCurves([[0,0],[13,49],[36,108],[108,161],[201,229],[255,255]]);
        surface.blendMode=BlendMode.SCREEN;surface.opacity=56;
        mask([[635,429],[799,328],[992,186],[1249,116],[1599,81],[1600,543],
            [1167,659],[854,545],[629,499]],41);
        var chrome=grad('Barniz  /  verde petróleo',1425,471,1267,132,'126369',49);
        chrome.blendMode=BlendMode.COLORBLEND;
        mask([[758,386],[1307,106],[1552,184],[1435,326],[1600,341],[1600,553],[1281,540],
            [1002,427],[762,534]],22);
        var detail=car.duplicate(chrome,ElementPlacement.PLACEBEFORE);d.activeLayer=detail;
        detail.name='Pincel seco  /  reflejos, remaches y llanta';detail.applyHighPass(1.8);
        detail.blendMode=BlendMode.OVERLAY;detail.opacity=60;
        var streak=surface.duplicate(detail,ElementPlacement.PLACEBEFORE);d.activeLayer=streak;
        streak.name='Reflejo de velocidad  /  laca';streak.applyMotionBlur(22,81);
        streak.opacity=21;streak.blendMode=BlendMode.SOFTLIGHT;
        var grit=car.duplicate(streak,ElementPlacement.PLACEBEFORE);d.activeLayer=grit;
        grit.name='Barrido de asfalto  /  punto de fuga';
        grit.applyMotionBlur(21,35);grit.opacity=57;
        mask([[0,579],[612,426],[649,541],[833,590],[909,682],[0,682]],21);
        var city=street(0,null,83,-147,1280);
        city.rasterize(RasterizeType.ENTIRELAYER);
        city.adjustLevels(14,206,1.24,16,255);
        city.rotate(-7,AnchorPosition.MIDDLECENTER);
        city.name='Doble exposición  /  centro de Rockport';
        mask([[135,0],[1198,0],[1033,76],[902,115],[801,188],[738,222],[571,242],[142,207]],20);
        var gold=grad('Sol de Rockport',846,256,801,4,'F4D64B',65);
        gold.blendMode=BlendMode.SOFTLIGHT;
        mask([[115,0],[1298,0],[804,323],[146,466]],61);
        var air=flare(779,204,218,90,'FFF7AF',96);
        mask([[398,0],[1118,0],[910,121],[794,221],[718,341],[491,386]],27);
        var sun=flare(817,175,88,49,'FFFBD3',86);
        mask([[678,0],[1095,0],[916,110],[804,202],[722,277],[591,282]],16);
        flare(839,181,84,3,'FFFAF2',65);
        var reflection=street(1,null,641,-69,1098);
        reflection.rasterize(RasterizeType.ENTIRELAYER);
        reflection.desaturate();reflection.adjustLevels(76,248,1,0,153);
        reflection.rotate(-19,AnchorPosition.MIDDLECENTER);
        reflection.blendMode=BlendMode.SCREEN;reflection.opacity=53;
        reflection.name='Reflejo urbano sobre el metal';
        mask([[804,389],[1106,295],[1280,220],[1437,181],[1353,290],[1120,334],[898,456]],9);
        // Headlight streaks and bounce light follow the existing paint lines.
        flare(1083,322,40,10,'CCF3FD',85);
        flare(1083,322,105,2,'D8FFF9',68);
        flare(1307,193,54,17,'FFF1D2',62);
        flare(1307,193,153,2,'F6E6AF',62);
        flare(1507,279,76,23,'F23214',24);
        // A thin veil of road dust over the existing contact shadow.
        var dust=car.duplicate(d.layers[0],ElementPlacement.PLACEBEFORE);d.activeLayer=dust;
        dust.name='Polvo de pista  /  luz dispersa';dust.desaturate();dust.adjustLevels(55,218,1,0,210);
        dust.applyMotionBlur(18,114);dust.applyGaussianBlur(4.5);
        dust.blendMode=BlendMode.SCREEN;dust.opacity=42;
        mask([[475,587],[650,545],[769,550],[1076,587],[1200,641],[1110,669],[903,631],[688,571]],12);
        var cast=grad('Quemado  /  suelo',521,704,584,494,'100F09',90);
        cast.blendMode=BlendMode.MULTIPLY;
        grad('Reserva de texto',83,422,687,441,'0A0E0C',94);
        grad('Tinta de asfalto',255,748,319,342,'0B0F0F',87);
        var stencil=signature(-160,112,1.09,.224,'0A0F0E');stencil.opacity=44;
        var tagDust=signature(-337,474,1.21,-.29,'D7CCAC');tagDust.opacity=10;
        // Underpainting in small chisel strokes carries the diagonal into the foreground.
        layer('Rotos de tinta  /  arrastre');
        poly([[13,451],[222,365],[317,362],[141,427]],'070A09');
        poly([[20,478],[226,420],[278,433],[84,464]],'080B09');
        poly([[494,336],[737,271],[661,318],[474,379]],'090B09');
        poly([[532,339],[726,294],[564,358]],'070908');
        poly([[101,202],[599,56],[590,72],[317,136]],'0B0C0B');
        poly([[81,209],[301,143],[231,173]],'070909');
        paperLogo();
        var foot=textLayer('Edición de PC','STANDARD EDITION','FranklinGothic-HeavyItalic',33,83,553,332,'E6E4D9',false,45);
        underprint(foot,7);
        var ver=textLayer('Versión','1.1.1','FranklinGothic-HeavyItalic',52,454,540,138,'FAF9EE',false,8);
        underprint(ver,10);
        layer('Régimen del motor  /  tinta de señalización');
        for(var i=0;i<36;i++) {
            var p=83+i*14;
            poly([[p,617],[p+4,606],[p+13,606],[p+9,617]],i<26?'E1D9C4':i<32?'CFB55E':'B75832');
        }
        grain(24);
    }
    function dispatch() {
        var day=street(3,[0,163,1443,1115],200,-118,1416);
        var haze=grad('Contraluz de tormenta',1161,144,1107,542,'F6CD85',38);
        haze.blendMode=BlendMode.SCREEN;
        mask([[722,0],[1499,0],[1427,282],[944,320],[695,389]],60);
        var town=street(6,[0,57,1192,930],-93,-66,1139);
        town.rasterize(RasterizeType.ENTIRELAYER);
        town.desaturate();town.adjustLevels(11,191,1.24,3,233);
        mask([[0,0],[962,0],[671,H],[0,H]],0);
        var blue=grad('Verde botella  /  sombras',231,460,677,213,'0C3030',64);
        blue.blendMode=BlendMode.COLORBLEND;
        grad('Reserva  /  cartel',127,195,791,351,'061014',95);
        var stain=printEdge(-88,35,887,-9,85,false);
        mask([[0,27],[841,21],[722,331],[128,453],[0,466]],45);
        var foot=printEdge(-18,289,838,173,95,false);
        mask([[0,192],[781,258],[681,556],[0,566]],25);
        grad('Reserva  /  asfalto',540,677,545,495,'070E0F',84);
        cut(962,291);
        var reflection=street(3,[749,611,1211,988],935,321,454);
        reflection.rasterize(RasterizeType.ENTIRELAYER);
        reflection.applyHighPass(2);reflection.blendMode=BlendMode.OVERLAY;reflection.opacity=51;
        mask([[1048,391],[1224,381],[1309,486],[1339,629],[981,619],[985,475]],11);
        stripes(90,95,30);
        textLayer('Marca','MW   /   2005','FranklinGothic-HeavyItalic',34,169,94,261,paper,false,120);
        tag(95,210,1.12,true);
        underprint(d.artLayers.getByName('UNLIMITED  /  lettering de punta plana'),14);
        var digits=textLayer('Parche','1.1.1','Impact',207,71,368,378,paper,true,8);
        underprint(digits,10);
        var metal=grad('Plata vieja',380,552,372,407,'6A8A91',70);metal.grouped=true;
        var scuff=printEdge(32,374,476,-2,27,false);scuff.grouped=true;
        textLayer('Edición','STANDARD','Impact',43,484,426,165,amber,true,25);
        textLayer('Paquete','EDITION','Impact',43,478,468,162,paper,true,112);
        layer('Perfil de tacómetro');
        for(var i=0;i<49;i++){
            var p=73+11*i, h=11+i/3;
            poly([[p,602],[p+h/3,602-h],[p+h/3+7,602-h],[p+7,602]],i<35?'D9B563':(i<44?'DD8040':'E05C36'));
        }
        grain(31);
        dispatchInks();
    }
    var layouts={cover:[1600,656,cover],launch:[1600,724,launch],local:[1553,358,localRace],
        dispatch:[1600,684,dispatch],rockport:[1600,684,rockport],
        skyline:[1600,616,skyline],pursuit:[1600,620,pursuit],
        garages:[1504,300,garages],discx:[1403,539,discx]};
    for(var frame=0;frame<streets.length;frame++) layouts[streets[frame]]=[1920,1200,drive];
    function section(top,bottom,name) {
        d.activeLayer=top;
        if (bottom.id!==top.id) {
            var dd=new ActionDescriptor(),rr=new ActionReference();
            rr.putIdentifier(c('Lyr '),bottom.id);dd.putReference(c('null'),rr);
            dd.putEnumerated(sid('selectionModifier'),sid('selectionModifierType'),sid('addToSelectionContinuous'));
            dd.putBoolean(c('MkVs'),false);executeAction(c('slct'),dd,DialogModes.NO);
        }
        var ref=new ActionReference();ref.putEnumerated(c('Lyr '),c('Ordn'),c('Trgt'));
        var m=new ActionDescriptor(),r=new ActionReference();r.putClass(sid('layerSection'));m.putReference(c('null'),r);m.putReference(c('From'),ref);
        executeAction(c('Mk  '),m,DialogModes.NO);
        var g=d.activeLayer;g.name=name;return g;
    }
    // Editorial captions live above the photographic treatment. The embedded
    // frame retains a clean view for comparing the original HUD and the artwork.
    var features=[
        ['FULL FRAME',369,'Startup and display resets keep','the active resolution.'],
        ['MINIMAP',282,'Split screen skips duplicate','map tile requests.'],
        ['ENGINE RPM',360,'The needle follows engine RPM,','even at idle.'],
        ['SHARED KEYS',397,'Split screen reads steering','on the first input sample.'],
        ['HUD CHECK',347,'Setup keeps the HUD if any','file is incompatible.'],
        ['SPLIT SCREEN',403,'The game reuses unchanged','HUD layouts between frames.'],
        ['STANDARD',326,'Install or update Unlimited','in one of 12 languages.']
    ];
    function featureInk(n) {
        var notes=features[n], x=70, y=(n===4||n===5)?418:80, nr='0'+(n+1);
        var right=x+151+notes[1], buff='0B0E0E', chalk='F6F4EB', brass='E3C37A';
        var field=grad('Fondo local  /  hollín',x-26,y+67,right+130,y+25,'0A1112',76);
        mask([[0,y-70],[right+100,y-60],[right+34,y+146],[right-84,y+239],[0,y+302]],46);
        var ink=layer('Tinta  /  huella oblicua');
        function dab(p,hex){
            var a=[];
            for(var j=0;j<p.length;j+=2)a.push([p[j]+x,p[j+1]+y]);
            poly(a,hex||buff);
        }
        var L=151+notes[1];
        dab([-29,66,-4,56,6,22,38,23,46,15,146,11,159,-9,389,-7,403,1,397,22,L+29,22,L+9,71,L+17,74,L-23,107,352,114,122,122,91,133,-16,132,0,106,-27,113]);
        dab([-60,88,77,34,160,21,114,44]);
        dab([98,126,157,109,L+41,100,386,117,349,116]);
        dab([108,126,330,114,174,130]);
        dab([-29,142,50,123,115,122,90,133],brass);
        dab([142,119,L+1,105,L-23,111,165,122],chalk);
        var surface=printEdge(x-26,y+28,L+42,-2,69,false,true);
        mask([[x-44,y+31],[right+18,y+13],[right+10,y+104],[x+16,y+146]],9);
        var number=textLayer('Entrega  /  '+nr,nr,'Impact',129,x-2,y+15,124,brass,true,-15);
        underprint(number,8);wear(number,56);
        var head=textLayer('Novedad  /  '+notes[0],notes[0],'Impact',86,x+141,y+31,notes[1],chalk,true,17);
        underprint(head,7);wear(head,40);
        var edition=textLayer('Serie','UNLIMITED   /   1.1.1','FranklinGothic-HeavyItalic',23,x+201,y,234,brass,false,91);
        underprint(edition,5);stripes(x+155,y+1,17);
        var sub=textLayer('Detalle',notes[2]+'\r'+notes[3],'FranklinGothic-HeavyItalic',35,x+2,y+148,null,'F7F6EC',false,0);
        var sw=px(sub.bounds[2])-px(sub.bounds[0]);
        if(sw>526){sub.textItem.horizontalScale=100*526/sw;position(sub,x+2,y+148);}
        underprint(sub,5);
        if(px(sub.bounds[3])>700||px(head.bounds[2])>694)throw Error('Caption outside composition');
        return section(d.layers[0],field,'1.1.1    '+notes[0]+'  /  '+nr);
    }
    function editorial(name) {
        var page=layouts[name];W=page[0];H=page[1];
        d=app.documents.add(W,H,72,'Unlimited '+name,NewDocumentMode.RGB,DocumentFill.TRANSPARENT,1,BitsPerChannelType.EIGHT,'sRGB IEC61966-2.1');
        d.activeLayer.name='Grafito';rect(0,0,W,H,black);
        page[2](name);
        // Leave the staging PSD clean when it is flattened by street() for
        // the next composite. The JPEG and proof use the annotated view.
        var caption=null;
        if (page[2]===drive) {
            var index=0;
            while(streets[index]!==name) index++;
            caption=featureInk(index);
            caption.visible=false;
            d.layerComps.add('01    Fotografía','Etalonaje, detalle y elementos del juego',false,false,true);
            caption.visible=true;
            d.layerComps.add('02    Unlimited 1.1.1','Notas de la versión',false,false,true);
            caption.visible=false;
        }
        var psd=new PhotoshopSaveOptions();psd.layers=true;psd.embedColorProfile=true;
        d.saveAs(new File(OUT+'/'+name+'.psd'),psd,true,Extension.LOWERCASE);
        if (caption) caption.visible=true;
        var web=new ExportOptionsSaveForWeb();
        web.format=SaveDocumentType.JPEG;web.optimized=true;web.quality=91;web.includeProfile=true;
        d.exportDocument(new File(OUT+'/'+name+'.jpg'),ExportType.SAVEFORWEB,web);
        d.flatten();d.resizeImage(UnitValue(850,'px'),null,72,ResampleMethod.BICUBICSHARPER);
        d.exportDocument(new File(SOURCE+'/'+name+'-proof.jpg'),ExportType.SAVEFORWEB,web);
        d.close(SaveOptions.DONOTSAVECHANGES); d=null;
    }
    function page(name) {
        if(layouts[name]) { editorial(name); return; }
        W=1600;H=1000;
        d=app.documents.add(W,H,72,'Unlimited '+name,NewDocumentMode.RGB,DocumentFill.TRANSPARENT,1,BitsPerChannelType.EIGHT,'sRGB IEC61966-2.1');
        d.activeLayer.name='Base  /  grafito';rect(0,0,W,H,black);
        if(name==='garage') {
            picture('nfsmw000.tga','Garaje  /  reencuadre',[0,0,1920,777],-210,69,1810);
            grad('Sombra del techo',0,72,0,222,black,100);
            grad('Máscara inferior',0,799,0,625,black,100);
            grad('Viñeta izquierda',273,500,974,553,black,100);
            grad('Zona de texto',370,490,852,615,black,92);
            atmosphere(name);
            stripes(84,80,28);textLayer('Año','2 0 0 5','Consolas-BoldItalic',30,163,83,112,paper,false,10);
            wordmark();
        } else if(name==='workshop') {
            picture('nfsmw001.tga','Taller  /  encuadre del piloto',[815,0,1920,744],298,0,1420);
            grad('Fundido inferior',0,830,0,544,black,100);
            grad('Fundido izquierdo',911,500,1248,552,black,100);
            layer('Panel oblicuo');
            poly([[0,0],[1109,0],[931,855],[0,855]],black);
            atmosphere(name);layer('Perfil ámbar');
            poly([[1104,0],[1111,0],[1054,275],[1047,275]],amber);
            badge();
        } else {
            picture('xbox360-split-screen.jpg','Rockport  /  parrilla',[11,7,508,270],550,128,1160);
            grad('Máscara superior',0,130,0,305,black,100);
            grad('Máscara inferior',0,735,0,542,black,100);
            grad('Viñeta izquierda',620,443,992,499,black,100);
            atmosphere(name);
            badge();
        }
        marks();save(name);
        d.close(SaveOptions.DONOTSAVECHANGES); d=null;
    }
    try {
        app.displayDialogs=DialogModes.NO;app.preferences.rulerUnits=Units.PIXELS;app.preferences.typeUnits=TypeUnits.PIXELS;
        if (new File(OUT+'/rockport.psd').exists)
            throw new Error('Use an empty staging folder. This directory contains a Rockport document.');
        for(var j=0;j<PAGES.length;j++) page(PAGES[j]);
        return 'OK '+PAGES.join(', ');
    } catch(e){return 'ERROR '+e.line+' '+e.message;}
    finally {
        if(scratch) scratch.close(SaveOptions.DONOTSAVECHANGES);
        if(d) d.close(SaveOptions.DONOTSAVECHANGES);
        if(initial) app.activeDocument=initial;
        app.preferences.rulerUnits=oldUnits;app.preferences.typeUnits=oldType;app.displayDialogs=oldDialogs;
    }
}());
