// Included inside desk_home. Reuse one PSRAM frame regardless of the gallery size.
static lv_obj_t *albumPhoto, *albumTime, *albumDate, *albumControls[4];
static lv_image_dsc_t albumFrame={{LV_IMAGE_HEADER_MAGIC,LV_COLOR_FORMAT_RGB565,0,480,320,960,0},
                                  desk_pack::PhotoBytes,nullptr,nullptr};
static uint8_t *albumPixels;
static unsigned loadedPhoto=UINT32_MAX;
static uint32_t slideSince;
static bool playing, controlsHidden, photoReady;

static bool readPhoto(unsigned index) {
    if (index==loadedPhoto) return true;
    if (!albumPixels)
        albumPixels=(uint8_t*)heap_caps_malloc(desk_pack::PhotoBytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    loadedPhoto=UINT32_MAX;
    if (!albumPixels || !desk_pack::photo(albumPixels,index)) return false;
    lv_image_cache_drop(&albumFrame);
    albumFrame.data=albumPixels;
    loadedPhoto=index;
    return true;
}
static void clockBackground(lv_obj_t *card) {
    if (desk_pack::info.count && readPhoto(desk_pack::info.cover)) {
        lv_obj_set_style_clip_corner(card,true,0);
        auto cover=lv_image_create(card);
        lv_image_set_src(cover,&albumFrame);
        lv_obj_center(cover);
        lv_image_set_scale(cover,152);
        lv_obj_set_style_image_opa(cover,115,0);
    } else {
        ring(card,79,-43,165,0x343434);
        ring(card,97,-25,129,0x343434);
    }
}

static void albumShow(int direction) {
    auto &index=desk_pack::current;
    const auto count=desk_pack::info.count;
    index=(index+count+direction)%count;
    photoReady=readPhoto(index);
    if (photoReady) {
        lv_image_set_src(albumPhoto,&albumFrame);
        lv_obj_invalidate(albumPhoto);
    } else {
        playing=false;
        if (controlsHidden) {
            controlsHidden=false;
            for (auto item:albumControls) if (item) hideWhen(item,false);
        }
        updateLabel(albumDate,"读取图片失败");
    }
    slideSince=millis();
}
static void albumAction(lv_event_t *event) {
    int step=eventValue(event);
    if (step) albumShow(step);
    else {
        playing=!playing;
        slideSince=millis();
    }
    updateLabel(lv_obj_get_child(albumControls[1],0),playing ? "暂停" : "播放");
}
static void updateAlbum(uint32_t now) {
    if (reminderOverlay) return;
    tm local{};
    char buf[48]="--:--";
    const bool valid=clockNow(local);
    if (valid) strftime(buf,sizeof(buf),"%H:%M",&local);
    updateLabel(albumTime,buf);
    if (playing && now-slideSince>=10000) {
        albumShow(1);
        if (!playing) {
            updateLabel(lv_obj_get_child(albumControls[1],0),"播放");
            return;
        }
    }
    if (!photoReady) return;
    char date[16]="";
    if (valid) strftime(date,sizeof(date),"%m/%d",&local);
    snprintf(buf,sizeof(buf),"%s    %u / %u",date,desk_pack::current+1,desk_pack::info.count);
    updateLabel(albumDate,buf);
}
static void albumPage() {
    albumPhoto=lv_image_create(body);
    lv_obj_add_flag(albumPhoto,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(albumPhoto,[](lv_event_t *) {
        controlsHidden=!controlsHidden;
        for (auto item:albumControls) if (item) hideWhen(item,controlsHidden);
    },LV_EVENT_CLICKED,nullptr);
    controlsHidden=playing=false;
    auto &theme=desk_pack::info;
    auto card=panel(body,16,16,196,112,theme.background,18);
    panel(card,15,17,22,4,theme.accent,2);
    albumTime=text(card,"--:--",13,22,178,&qiye_digits);
    lv_obj_set_style_text_letter_space(albumTime,-2,0);
    albumDate=text(card,"",16,80,174);
    colorText(albumTime,theme.foreground);
    colorText(albumDate,theme.foreground);
    albumControls[3]=button("返回桌面",348,254,116,50,navigate,Home);
    if (theme.count>1) {
        albumControls[0]=button("上一张",16,254,102,50,albumAction,-1);
        albumControls[1]=button("播放",125,254,100,50,albumAction,0,true);
        albumControls[2]=button("下一张",232,254,102,50,albumAction,1);
    } else {
        albumControls[0]=albumControls[1]=albumControls[2]=nullptr;
    }
    albumShow(0);
    updateAlbum(millis());
}
