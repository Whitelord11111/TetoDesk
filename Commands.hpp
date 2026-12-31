#pragma once
namespace commands {
constexpr int closeId=650, ignoreId=651, first=660, rows=8, fps30=675, fps60=676, fps90=677, fps120=678, fps200=679, fpsAuto=680, panelDiagnostics=681;
struct Entry {int id; wstring label; int icon; int wallpaper=-1;};
inline bool visible=false;
inline int cursor=0;
inline wstring query;
inline vector<Entry> items;

wstring lower(wstring s){
    if(!s.empty())CharLowerBuffW(s.data(),DWORD(s.size()));
    for(auto &ch:s)if(ch==L'ё')ch=L'е';
    return s;
}
void filter(){
    items.clear();cursor=0;
    wstring q=lower(query);
    auto add=[&](int id,const wchar_t *ru,const wchar_t *en,int icon,const wchar_t *tags=L""){
        if(q.size()){
            wstring hay=lower(wstring(ru)+L" "+en+L" "+tags);
            for(size_t start=0;start<q.size();){
                auto end=q.find(L' ',start);
                if(hay.find(q.substr(start,end-start))==wstring::npos)return;
                if(end==wstring::npos)break;
                start=end+1;
            }
        }
        items.push_back({id,tr(ru,en),icon});
    };
    add(A_MIXER,L"Микшер громкости",L"Volume mixer",0xe767,L"system apps звук приложения система аудио");
    add(A_NETWORK,L"Подключения к сети",L"Network connections",0xe774,L"сеть интернет wifi wi-fi ethernet internet");
    add(A_NEW_TASK,L"Добавить задачу",L"Add a task",0xe710,L"todo заметки");
    add(A_NEW_DAILY,L"Новая ежедневная задача",L"New daily task",0xe8ee,L"повтор repeat");
    add(A_RECOVER,L"Восстановить док",L"Restore the dock",0xe777,L"вернуть панель windows пропал reset show taskbar");
    add(A_SAFE,recovery::safe?L"Вернуть рабочий стол":L"Безопасный запуск",recovery::safe?L"Restore desktop":L"Safe mode",0xe72e);
    add(A_PAUSE,paused?L"Возобновить анимацию":L"Приостановить анимацию",paused?L"Resume animation":L"Pause animation",paused?0xe768:0xe769,L"пауза обои фон wallpaper effects");
    add(A_OVERLAYS,L"Эффект поверх обоев",L"Wallpaper overlay",0xe790,L"анимация animation");
    add(A_MUSIC_EDIT,L"Настроить музыкальную сцену на столе",L"Music scene desktop layout",0xe7c2,L"музыка сатурн размер прозрачность положение music saturn size opacity position");
    add(A_GRID,L"Магнитная сетка виджетов",L"Snap widgets to grid",0xe80a,L"выравнивание привязка");
    add(A_ALIGN_WIDGETS,L"Выровнять края виджетов",L"Align widget edges",0xe80a,L"привязка сетка стыки align snap");
    add(A_FLOAT,L"Форма острова",L"Island shape",0xe91b,L"чёлка плавающий floating notch");
    add(A_THEME,L"Сменить тему",L"Switch theme",0xe793,L"light dark светлая темная");
    add(A_LANG,L"Сменить язык",L"Change language",0xe774,L"english русский английский");
    add(A_SCREEN,L"Выбрать монитор",L"Select display",0xe7f4,L"экран monitor");
    add(A_MUTE,L"Включить или выключить звук",L"Toggle mute",0xe74f);
    add(A_ECO,L"Экономия ресурсов",L"Power saving",0xe945,L"эко eco производительность");
    add(panelDiagnostics,
        p.panelDiagnostics ? L"Выключить журнал панелей" : L"Включить журнал панелей",
        p.panelDiagnostics ? L"Disable panel diagnostics" : L"Enable panel diagnostics",
        0xe9d9,L"диагностика дока лог dock debug log");
    add(fpsAuto,L"Частота кадров по монитору",L"Match display refresh rate",0xe9d9,L"авто auto fps гц hz 144 165 200 240");
    add(fps200,L"Установить 200 FPS",L"Set 200 FPS",0xe9d9,L"кадры частота");
    add(fps30,L"Установить 30 FPS",L"Set 30 FPS",0xe9d9,L"кадры частота");
    add(fps60,L"Установить 60 FPS",L"Set 60 FPS",0xe9d9,L"кадры частота");
    add(fps90,L"Установить 90 FPS",L"Set 90 FPS",0xe9d9,L"кадры частота");
    add(fps120,L"Установить 120 FPS",L"Set 120 FPS",0xe9d9,L"кадры частота");
    add(A_AUTOHIDE,L"Автоскрытие дока",L"Auto-hide dock",0xe8a9);
    add(A_DOCK_SIZE_100,L"Сбросить размер дока на 100%",L"Reset dock size to 100%",0xe8a9,L"размер дока масштаб dock size scale");
    add(A_IMPORT,L"Добавить свои обои",L"Add wallpapers",0xe8b9,L"фото видео video import выбрать");
    add(A_LIBRARY,L"Мои обои",L"My wallpapers",0xe80a,L"библиотека коллекция gallery library");
    if (!p.custom.empty()) add(A_REMOVE_WALLPAPER,L"Удалить свои обои",L"Remove custom wallpaper",0xe74d,
                               L"убрать фон картинку видео delete image video");
    for(int i=0;i<7;i++)add(A_TAB+i,pages.ru[i],pages.en[i],0xe8a7,i==5?L"автозапуск startup login":i==6?L"настройки settings":L"");
    for(int i=0;i<COUNT;i++){
        wstring ru=wstring(L"Виджет  ·  ")+names.ru[i],en=wstring(L"Widget  ·  ")+names.en[i];
        add(A_WIDGET+i,ru.c_str(),en.c_str(),0xe80a,i==GLOBE?L"teto 04":L"");
    }
    for(int i=0;i<7;i++){
        wstring ru=wstring(L"Обои  ·  ")+modes.ru[i],en=wstring(L"Wallpaper  ·  ")+modes.en[i];
        add(A_EFFECT+i,ru.c_str(),en.c_str(),0xe790,L"эффект effect");
    }
    if(!q.empty()) for(int i=0;i<wallLib::size();++i) {
        const wchar_t *name=PathFindFileNameW(wallLib::files[i].c_str());
        if(lower(name).find(q)!=wstring::npos)
            items.push_back({A_LIBRARY,wstring(tr(L"Обои  ·  ",L"Wallpaper  ·  "))+name,0xe91b,i});
    }
}
int startRow(){return clamp(cursor-rows/2,0,max(0,int(items.size())-rows));}
void moveBy(int count){cursor=clamp(cursor+count,0,max(0,int(items.size())-1));}
void draw(C &c){
    if(!visible)return;
    if(c.b)c.b->hits.clear();
    c.hit(closeId,0,0,DW,DH);c.box(0,0,DW,DH,0,0x99050910);
    int left=(DW-600)/2,top=90;
    c.hit(ignoreId,left,top,600,526);
    c.box(left,top,600,526,22,ink,edgeHi);
    float x=left+16,y=top+14;
    c.ic(0xe721,x+23,y+24,18,ac);
    c.tx(query.empty()?tr(L"Поиск настроек, команд и обоев",L"Search settings, commands and wallpapers"):query.c_str(),x+47,y,447,48,18,query.empty()?muted:fg,1);
    c.btn(closeId,x+504,y+8,58,32,L"Esc");
    c.line(x,y+57,x+568,y+57,edge);
    if(items.empty())c.tx(tr(L"Совпадений нет",L"No matches"),x,y+132,568,60,16,muted,1,1);
    for(int i=startRow();i<min(int(items.size()),startRow()+rows);++i){
        auto &v=items[i];float sy=y+68+49.f*(i-startRow());int hit=first+(i-startRow());
        bool hover=c.hit(hit,x,sy,568,46);
        if(i==cursor || hover)c.box(x,sy,568,46,10,i==cursor?op(ac,38):surfRaised);
        c.ic(v.icon,x+24,sy+23,16,i==cursor?ac:muted);
        c.tx(v.label,x+48,sy,442,46,15,fg,1);
        if(i==cursor)c.mono(L"Enter",x+485,sy,65,46,12,muted,2);
    }
    c.line(x,y+466,x+568,y+466,edge);
    c.tx(tr(L"↑ ↓   Выбор      Enter   Выполнить",L"↑ ↓   Navigate      Enter   Run"),x+8,y+470,420,36,12,muted);
    c.mono(num(items.empty()?0:cursor+1)+L" / "+num(int(items.size())),x+451,y+470,100,36,12,muted,2);
}
}
