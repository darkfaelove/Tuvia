/* GPL-3.0-only. The watch page: comments and replies, the details/comments
 * pager, playback controls and fullscreen, opening a video, the video action
 * row (rating, sharing, downloads), seeking and live broadcast controls. */
#include "paf_ui/probe_internal.h"

namespace vt_probe {

// Original RCO UVs for the moving corner masks. Keep texture samples in
// stationary header coordinates while only the mask silhouette travels.
struct WatchTabBackground {
    const char *id;
    int right;
    float x,y,width,height;
    graph::PlaneObj *plane;
};
WatchTabBackground watch_tab_backgrounds[]={
    {"watch_tabs_gray_left", 0, 0.0f, 0.0f, 0.5f, 0.796875f, nullptr},
    {"watch_tabs_bottom_left_51", 0, 0.0f, 0.796875f, 0.497395833f, 0.09375f, nullptr},
    {"watch_tabs_bottom_left_57", 0, 0.0f, 0.890625f, 0.494791667f, 0.03125f, nullptr},
    {"watch_tabs_bottom_left_59", 0, 0.0f, 0.921875f, 0.4921875f, 0.015625f, nullptr},
    {"watch_tabs_bottom_left_60", 0, 0.0f, 0.9375f, 0.489583333f, 0.015625f, nullptr},
    {"watch_tabs_bottom_left_61", 0, 0.0f, 0.953125f, 0.486979167f, 0.015625f, nullptr},
    {"watch_tabs_bottom_left_62", 0, 0.0f, 0.96875f, 0.481770833f, 0.015625f, nullptr},
    {"watch_tabs_bottom_left_63", 0, 0.0f, 0.984375f, 0.471354167f, 0.015625f, nullptr},
    {"watch_tabs_corner_left_00", 0, 0.5f, 0.0f, 0.028645833f, 0.015625f, nullptr},
    {"watch_tabs_corner_left_01", 0, 0.5f, 0.015625f, 0.018229167f, 0.015625f, nullptr},
    {"watch_tabs_corner_left_02", 0, 0.5f, 0.03125f, 0.013020833f, 0.015625f, nullptr},
    {"watch_tabs_corner_left_03", 0, 0.5f, 0.046875f, 0.010416667f, 0.015625f, nullptr},
    {"watch_tabs_corner_left_04", 0, 0.5f, 0.0625f, 0.0078125f, 0.015625f, nullptr},
    {"watch_tabs_corner_left_05", 0, 0.5f, 0.078125f, 0.005208333f, 0.03125f, nullptr},
    {"watch_tabs_corner_left_07", 0, 0.5f, 0.109375f, 0.002604167f, 0.078125f, nullptr},
    {"watch_tabs_gray_right", 1, 0.5f, 0.0f, 0.5f, 0.796875f, nullptr},
    {"watch_tabs_bottom_right_51", 1, 0.502604167f, 0.796875f, 0.497395833f, 0.09375f, nullptr},
    {"watch_tabs_bottom_right_57", 1, 0.505208333f, 0.890625f, 0.494791667f, 0.03125f, nullptr},
    {"watch_tabs_bottom_right_59", 1, 0.5078125f, 0.921875f, 0.4921875f, 0.015625f, nullptr},
    {"watch_tabs_bottom_right_60", 1, 0.510416667f, 0.9375f, 0.489583333f, 0.015625f, nullptr},
    {"watch_tabs_bottom_right_61", 1, 0.513020833f, 0.953125f, 0.486979167f, 0.015625f, nullptr},
    {"watch_tabs_bottom_right_62", 1, 0.518229167f, 0.96875f, 0.481770833f, 0.015625f, nullptr},
    {"watch_tabs_bottom_right_63", 1, 0.528645833f, 0.984375f, 0.471354167f, 0.015625f, nullptr},
    {"watch_tabs_corner_right_00", 1, 0.471354167f, 0.0f, 0.028645833f, 0.015625f, nullptr},
    {"watch_tabs_corner_right_01", 1, 0.481770833f, 0.015625f, 0.018229167f, 0.015625f, nullptr},
    {"watch_tabs_corner_right_02", 1, 0.486979167f, 0.03125f, 0.013020833f, 0.015625f, nullptr},
    {"watch_tabs_corner_right_03", 1, 0.489583333f, 0.046875f, 0.010416667f, 0.015625f, nullptr},
    {"watch_tabs_corner_right_04", 1, 0.4921875f, 0.0625f, 0.0078125f, 0.015625f, nullptr},
    {"watch_tabs_corner_right_05", 1, 0.494791667f, 0.078125f, 0.005208333f, 0.03125f, nullptr},
    {"watch_tabs_corner_right_07", 1, 0.497395833f, 0.109375f, 0.002604167f, 0.078125f, nullptr},
};

float comment_panel_width() {
    // Portrait Shorts open comments as a full-width sheet.
    return shorts_visible ? (shorts_portrait ? VT_SHORTS_PORTRAIT_WIDTH : 344) : 366;
}

void layout_comment_item(ui::ListItem *item,const yt_comment_t &comment,unsigned lines,float width) {
    VtCommentLayout layout;
    vt_comment_layout(lines,comment.text[0]!=0,comment.reply_token[0]!=0,&layout);
    const float text_width = width - (watch_local_itag ? 24 : 68);
    item->SetSize(width,layout.row_height,0);
    item->FindChild("comment_open")->SetSize(width,layout.open_height,0);
    item->FindChild("comment_author")->SetSize(text_width,24,0);
    item->FindChild("comment_meta")->SetSize(text_width,20,0);
    item->FindChild("comment_body")->SetSize(text_width,layout.body_height,0);
    if (watch_local_itag) {
        item->FindChild("comment_author")->SetPos(12, -6, 0);
        item->FindChild("comment_meta")->SetPos(12, -32, 0);
        item->FindChild("comment_body")->SetPos(12, -54, 0);
    }
    auto *replies=item->FindChild("comment_replies");
    replies->SetSize(text_width,32,0);replies->SetPos(56,-layout.replies_top,0);
    item->FindChild("icon_comment_reply")->SetPos(16-text_width/2,0,0);
    auto *divider=item->FindChild("comment_divider");
    divider->SetSize(width-24,1,0);divider->SetPos(0,0.5f-layout.row_height/2,0);
}

class CommentFactory : public ui::listview::ItemFactory {
public:
    explicit CommentFactory(int group) : group_(group) {}
    ui::ListItem *Create(CreateParam &param) override {
        const auto before = param.parent->GetChildrenNum();
        Plugin::TemplateOpenParam params;
        plugin->TemplateOpen(param.parent, "comment_template", params);
        if (param.parent->GetChildrenNum() <= before) return nullptr;
        auto *item = static_cast<ui::ListItem *>(param.parent->GetChild(before));
        int i = param.cell_index;
        if (i < 0 || i >= comment_count[group_]) return item;
        const yt_comment_t &comment = comment_items[group_][i];
        float width=comment_panel_width();
        layout_comment_item(item,comment,comment_lines[group_][i]?comment_lines[group_][i]:3,width);
        label(item, "comment_author", comment.author);
        auto *avatar = item->FindChild("comment_avatar");
        if (watch_local_itag) avatar->Hide();
        else vt_avatar_bind(avatar, comment.avatar_url, nullptr, group_ ? VT_AVATAR_REPLIES : VT_AVATAR_COMMENTS);
        auto *body=static_cast<ui::Text *>(item->FindChild("comment_body"));
        body->SetLayoutAttribute(graph::TextLayoutAttribute_WordWrap,true);
        body->SetLayoutAttribute(graph::TextLayoutAttribute_LinePitch,float(VT_COMMENT_LINE_PITCH));
        body->SetLayoutAttribute(graph::TextLayoutAttribute_Ellipsis,false);
        paf::wstring text;common::Utf8ToUtf16(comment.text,&text);body->SetString(text);
        // Measure once after the cell is attached. Do not clip long comments to
        // a fixed preview or expose the measurement box over neighbouring rows.
        comment_measure[group_][i]=0;
        if (!comment_lines[group_][i]) {
            comment_measure[group_][i]=2;
            if (comment.text[0]) {
                body->SetSize(width - (watch_local_itag ? 24 : 68), VT_COMMENT_LINE_LIMIT*VT_COMMENT_LINE_PITCH+4, 0);
                body->SetMetaAlpha(0);
            }
        }
        char meta[176], likes[64] = "";
        if (comment.likes[0]) snprintf(likes, sizeof likes, vt_str(S_COMMENT_LIKES), comment.likes);
        snprintf(meta, sizeof meta, "%s%s%s", comment.published, likes[0] ? "  /  " : "", likes);
        label(item, "comment_meta", meta);
        bind(item, "comment_open", (group_ ? 4000 : 3000) + i);
        if (comment.reply_token[0]) {
            char replies[96];
            if (comment.replies[0]) snprintf(replies, sizeof replies, vt_str(S_COMMENT_REPLIES), comment.replies);
            else snprintf(replies, sizeof replies, "%s", vt_str(S_VIEW_REPLIES));
            label(item, "comment_replies", replies);
            bind(item, "comment_replies", 5000 + group_ * comment_limit + i);
        } else item->FindChild("comment_replies")->Hide();
        return item;
    }
    void Dispose(DisposeParam &param) override {
        vt_avatar_unbind(param.list_item->FindChild("comment_avatar"));
        ui::listview::ItemFactory::Dispose(param);
    }
private:
    int group_;
};

ui::listview::ItemFactory *new_comment_factory(int group) { return new CommentFactory(group); }

ui::ListView *comment_list(int group) {
    auto *watch=media_page();
    return static_cast<ui::ListView *>(watch->FindChild(group ? "reply_list" : "comment_list"));
}

void measure_comment_rows() {
    if (!media_page() || !comments || fullscreen) return;
    int group=comment_replies?1:0;
    bool pending=false;
    for (int i=0;i<comment_count[group];++i) if (comment_measure[group][i]) { pending=true;break; }
    if (!pending) return;
    auto *list=comment_list(group);
    float width=comment_panel_width();
    bool changed=false;
    list->BlockSync();
    for (int i=0;i<comment_count[group];++i) {
        if (!comment_measure[group][i] || --comment_measure[group][i]) continue;
        auto *item=list->GetListItem(0,i);
        if (!item) continue;
        auto *body=static_cast<ui::Text *>(item->FindChild("comment_body"));
        uint32_t lines=0;body->GetLineCount(lines);
        if (!lines && comment_items[group][i].text[0]) { comment_measure[group][i]=2;continue; }
        comment_lines[group][i]=lines;
        layout_comment_item(item,comment_items[group][i],lines,width);
        body->SetMetaAlpha(1);
        VtCommentLayout layout;
        vt_comment_layout(lines,comment_items[group][i].text[0]!=0,
                          comment_items[group][i].reply_token[0]!=0,&layout);
        list->SetCellSize(0,i,math::v4(width,layout.row_height));changed=true;
    }
    list->UnblockSync();
    if (changed) list->SyncViewSize();
}

bool comment_continuation(int mode) { return mode == 2 || mode == 4; }

void show_comment_loading(ui::Scene *page, bool visible) {
    const bool continuing = comment_continuation(comment_retry.option);
    loading(page, "comments_busy", comment_busy_visible, visible && !continuing);
    loading(page, "comments_more_busy", comment_page_busy, visible && continuing);
}

void draw_watch_pager() {
    if (!watch) return;
    const float mix=watch_pager.position, center=-96+192*mix;
    const bool between=mix>0 && mix<1, busy=vt_watch_pager_busy(&watch_pager);
    auto *suggested=watch->FindChild("watch_suggested_page");
    auto *panel=watch->FindChild("comments_panel");
    suggested->SetPos(-384*mix,0,0);
    panel->SetPos(383-384*mix,0,0);
    suggested->SetActivate(!busy && !comments);
    panel->SetActivate(!busy && comments);
    if (mix<1) suggested->Show(); else suggested->Hide();
    if (mix>0) panel->Show(); else panel->Hide();
    for (const char *id:{"watch_side_viewport","watch_tabs_viewport","watch_tabs_backdrop"}) {
        auto *widget=watch->FindChild(id);
        if (fullscreen) widget->Hide(); else widget->Show();
    }
    auto *left=watch->FindChild("watch_tabs_background_left");
    auto *right=watch->FindChild("watch_tabs_background_right");
    left->SetPos(center-192,0,0);right->SetPos(center+192,0,0);
    for (const auto &part:watch_tab_backgrounds) {
        if (!part.plane || (part.right?mix==1:mix==0)) continue;
        // Moving masks sample the same source pixel at each screen position.
        // The const-reference API avoids the firmware vector-return boundary.
        float shift=(part.right?mix:mix-1)*0.5f;
        part.plane->SetTexRegion(math::v4(part.x+shift,part.y,part.width,part.height));
    }
    if (mix>0) left->Show(); else left->Hide();
    if (mix<1) right->Show(); else right->Hide();
    watch->FindChild("watch_tab_selected")->SetPos(center,0,0);
    auto *flat=watch->FindChild("watch_tab_flat");
    flat->SetSize(between?150:171,64,0);
    flat->SetPos(between?0:mix==1?10.5f:-10.5f,0,0);
    auto *inner_left=watch->FindChild("watch_tab_inner_left");
    auto *inner_right=watch->FindChild("watch_tab_inner_right");
    if (mix>0) inner_left->Show(); else inner_left->Hide();
    if (mix<1) inner_right->Show(); else inner_right->Hide();
    auto *shadow_left=watch->FindChild("watch_tabs_shadow_comments");
    auto *shadow_right=watch->FindChild("watch_tabs_shadow_suggested");
    if (mix==1) shadow_left->Show(); else shadow_left->Hide();
    if (mix==0) shadow_right->Show(); else shadow_right->Hide();
    // Both exact corner masks can be visible during travel. Use a smaller
    // native shadow only then, keeping the shared Camera draw buffer bounded.
    for (const char *id:{"watch_tabs_motion_shadow_left","watch_tabs_motion_shadow_right"}) {
        auto *shadow=watch->FindChild(id);shadow->SetPos(center,0,0);
        if (between) shadow->Show(); else shadow->Hide();
    }
    show_comment_loading(watch, comment_loading && mix > 0 && !fullscreen);
}

void reset_watch_pager() {
    vt_watch_pager_reset(&watch_pager,comments);
    watch_tab_pending=-1;
    draw_watch_pager();
}

void poll_watch_pager() {
    if (!watch || shorts_visible) return;
    if (!watch->IsActivated() || fullscreen || watch_entry_until || watch_close_pending ||
        home_return_until || info || player_options || vt_dialog_active() ||
        vt_settings_active() || quitting) {
        if (vt_watch_pager_busy(&watch_pager) || watch_pager.swipe.tracking) reset_watch_pager();
        return;
    }
    namespace touch=inputdevice::touchscreen;
    int contacts=0,pointer=watch_pager.swipe.pointer;bool pressed=false;
    for (int i=0;i<touch::MAX_REGION_NUM;++i) {
        const touch::Data *point=nullptr;touch::GetData(touch::PORT_FRONT,i,&point);
        if (point && (point->state==touch::Data::STATE_PRESS || point->state==touch::Data::STATE_MOVE)) {
            if (!contacts) { pointer=i;pressed=point->state==touch::Data::STATE_PRESS; }
            ++contacts;
        }
    }
    float x=watch_pager.swipe.last_x,y=watch_pager.swipe.last_y;
    if (contacts==1 || (!contacts && watch_pager.swipe.tracking)) {
        float px=x,py=y;
        if (touch::GetPointFromTopleft(touch::PORT_FRONT,pointer,px,py)>=0) { x=px;y=py; }
    }
    uint64_t now=sceKernelGetProcessTimeWide();
    bool moving=vt_watch_pager_busy(&watch_pager);
    const int target_before=watch_pager.target;
    int dragged=vt_watch_pager_touch(&watch_pager,contacts,pointer,pressed,x,y,now);
    if (dragged && watch_pager.target!=target_before) play_page_swipe_sound();
    // PAF can queue a button tap before this tick sees the drag release.
    if (dragged) watch_tab_pending=-1;
    if (watch_tab_pending>=0 && !watch_pager.swipe.tracking) {
        vt_watch_pager_select(&watch_pager,watch_tab_pending,now);watch_tab_pending=-1;
    }
    vt_watch_pager_tick(&watch_pager,now);
    if (dragged || moving || vt_watch_pager_busy(&watch_pager)) {
        if (!vt_watch_pager_busy(&watch_pager)) comments=watch_pager.page!=0;
        draw_watch_pager();
    }
    // Reveal the incoming native busy indicator immediately; API completion
    // never controls the drag or settling clock. Preserve any loaded replies.
    if ((watch_pager.position>0 || watch_pager.target==1) && !comment_loaded[0] && !comment_loading && !comment_error)
        request_comments("",comments_newest?1:0);
}

void update_comment_panel() {
    auto *watch=media_page();
    if (!watch) return;
    auto *panel = watch->FindChild("comments_panel");
    if (!shorts_visible) draw_watch_pager();
    else if (comments && !fullscreen) panel->Show(); else panel->Hide();
    if (shorts_visible) {
        auto *viewport = watch->FindChild("comments_viewport");
        const bool open = comments && !fullscreen;
        viewport->SetActivate(open);
        if (open) viewport->Show(); else viewport->Hide();
        if (!comments) reset_comment_sheet();
        show_short_details();
        home->FindChild("icon_message")->SetTexture(plugin->GetTexture(comments?"icon_message_selected":"icon_message"));
    }
    if (!shorts_visible) {
        auto *empty = watch->FindChild("suggested_empty");
        auto *original = watch->FindChild("open_original_video");
        if ((related_failed || watch_local_itag) && !fullscreen) empty->Show(); else empty->Hide();
        const bool available = watch_local_itag && !fullscreen;
        original->SetActivate(available);
        if (available) original->Show(); else original->Hide();
    }
    int group = comment_replies ? 1 : 0;
    comment_list(1 - group)->Hide(); comment_list(group)->Show();
    if (comment_replies) {
        watch->FindChild("comment_sort")->Hide(); watch->FindChild("comment_back")->Show();
    } else {
        watch->FindChild("comment_back")->Hide();
        auto *sort = watch->FindChild("comment_sort");
        sort->SetActivate(!watch_local_itag);
        if (watch_local_itag) sort->Hide(); else sort->Show();
    }
    label(watch, "comment_sort", vt_str(comments_newest ? S_SORT_NEWEST : S_SORT_TOP));
    // Keep the icon next to the two short, right-aligned captions.
    const float caption_width = comments_newest ? 74.0f : 36.0f;
    float panel_width=comment_panel_width();
    rect(watch->FindChild("icon_comment_sort"), panel_width - 12 - caption_width - 4 - 32,
        4, 32, 32, panel_width, 40);
    if (shorts_visible) show_comment_loading(watch, comment_loading && comments && !fullscreen);
    auto *empty = watch->FindChild("comments_empty");
    if (!comment_count[group] && !comment_loading) empty->Show(); else empty->Hide();
    auto *retry = watch->FindChild("comment_retry_button");
    const bool failed = comment_error && !comment_loading;
    retry->SetActivate(failed);
    if (failed) retry->Show(); else retry->Hide();
}

void request_comments(const char *token, int mode) {
    auto *watch=media_page();
    if (!watch || watch_local_itag) return;
    // Copy before assigning: retry may pass this request's own token.
    PbRequest next = {}; next.kind = PB_COMMENTS; next.option = mode;
    next.video = selected_video; next.generation = ++comment_generation;
    snprintf(next.text, sizeof next.text, "%s", token ? token : "");
    comment_request = comment_retry = next;
    if (mode == 3) {
        if (comment_count[1]) comment_list(1)->DeleteCell(0, 0, comment_count[1]);
        comment_count[1] = 0;
        if (shorts_visible) shorts_comment_rows[1]=0;
        comment_tokens[1][0] = 0; comment_loaded[1] = false;
    }
    comment_requested = comment_loading = true; comment_error = false;
    if (job == PB_COMMENTS || job == PB_THUMB || job == PB_AVATAR ||
        job == PB_DETAILS || job == PB_SUBSCRIPTION_STATE) { pb_cancel(); discard_result = true; }
    update_comment_panel();
}

void apply_comments(const yt_comments_page_t &page, int mode) {
    auto *watch=media_page();
    int group = mode >= 3 ? 1 : 0;
    auto *list = comment_list(group);
    const bool append = comment_continuation(mode);
    if (!append && comment_count[group]) {
        list->DeleteCell(0, 0, comment_count[group]); comment_count[group] = 0;
    }
    int accepted[YT_COMMENT_PAGE_MAX];
    int added = 0;
    for (int i = 0; i < page.count; ++i) {
        bool duplicate = false;
        const char *id = page.items[i].id;
        for (int j = 0; id[0] && !duplicate && j < comment_count[group]; ++j)
            duplicate = !strcmp(id, comment_items[group][j].id);
        for (int j = 0; id[0] && !duplicate && j < added; ++j)
            duplicate = !strcmp(id, page.items[accepted[j]].id);
        if (!duplicate) accepted[added++] = i;
    }
    const int drop = comment_count[group] + added - comment_limit;
    int anchor = -1;
    if (drop > 0) {
        anchor = visible_anchor(list, comment_count[group]) - drop;
        if (anchor < 0) anchor = 0;
        list->BlockSync();
        list->DeleteCell(0, 0, comment_count[group]);
        comment_count[group] -= drop;
        ::memmove(comment_items[group], comment_items[group] + drop, comment_count[group] * sizeof(yt_comment_t));
        ::memmove(comment_lines[group], comment_lines[group] + drop, comment_count[group] * sizeof(unsigned));
        memset(comment_measure[group], 0, sizeof comment_measure[group]);
    }
    const int first = comment_count[group];
    for (int i = 0; i < added; ++i) {
        comment_lines[group][comment_count[group]] = comment_measure[group][comment_count[group]] = 0;
        comment_items[group][comment_count[group]++] = page.items[accepted[i]];
    }
    if (drop > 0) {
        list->InsertCell(0, 0, comment_count[group]);
        for (int i = 0; i < first; ++i) if (comment_lines[group][i]) {
            const auto &comment = comment_items[group][i];
            VtCommentLayout layout;
            vt_comment_layout(comment_lines[group][i], comment.text[0] != 0, comment.reply_token[0] != 0, &layout);
            list->SetCellSize(0, i, math::v4(comment_panel_width(), layout.row_height));
        }
        list->UnblockSync();
        list->SyncViewSize();
        list->SetFocus(0, anchor, ui::ListView::FOCUS_ALIGN_TYPE_TAIL, nullptr);
    } else if (added) list->InsertCell(0, first, added);
    // Stop if the server repeats its cursor or provides no new rows.
    comment_tokens[group][0] = '\0';
    if ((!append || added) && strcmp(page.continuation, comment_retry.text))
        snprintf(comment_tokens[group], sizeof comment_tokens[group], "%s", page.continuation);
    comment_loaded[group] = true;
    label(watch, "comments_empty", page.message[0] ? page.message : vt_str(group ? S_NO_REPLIES : S_NO_COMMENTS));
    if (shorts_visible) shorts_comment_rows[group]=comment_count[group];
    update_comment_panel();
}

void comment_closed(int result) {
    if (comment_dialog_parent) comment_dialog_parent->SetActivate(true);
    comment_dialog_parent = nullptr;
    if (watch) set_controls_visible(controls_before_comment);
    set_infobar(!fullscreen);
    if (result < 0) vt_paf_log("Native comment dialog could not be displayed");
}

void comment_detail(int group, int index) {
    auto *watch=media_page();
    if (!watch || vt_dialog_active() || index < 0 || index >= comment_count[group]) return;
    const yt_comment_t &comment = comment_items[group][index];
    char likes[64] = "";
    if (comment.likes[0]) snprintf(likes, sizeof likes, vt_str(S_COMMENT_LIKES), comment.likes);
    char body[4400]; snprintf(body, sizeof body, "%s%s%s\n\n%s%s", comment.published,
        likes[0] ? "  /  " : "", likes, comment.text, comment.truncated ? vt_str(S_COMMENT_SHORTENED) : "");
    if (!vt_dialog_open(plugin, comment.author, body, comment_closed)) return;
    vt_dialog_finish(body);
    comment_dialog_parent = watch; controls_before_comment = controls_visible;
    watch->SetActivate(false); set_controls_visible(false); set_infobar(true);
}

void set_controls_visible(bool visible, bool animate) {
    if (!watch) return;
    controls_visible = visible;
    const char *ids[] = {"video_controls", "control_more", "control_back"};
    for (const char *id : ids) {
        auto *widget = watch->FindChild(id);
        const bool corner = strcmp(id, "video_controls") != 0;
        const bool shown = visible || (corner && !fullscreen);
        widget->SetActivate(shown);
        if (animate && (!corner || fullscreen)) {
            if (shown) widget->Show(common::transition::Type_FadeinFast);
            else widget->Hide(common::transition::Type_FadeinFast);
        } else {
            if (shown) widget->Show(); else widget->Hide();
        }
    }
}

void layout_video_controls(float width, float height) {
    rect(watch->FindChild("video_tap"), 0, 0, width, height, width, height);
    rect(watch->FindChild("video_busy"), (width - 80) / 2, (height - 80) / 2, 80, 80, width, height);
    rect(watch->FindChild("video_controls"), 0, 0, width, height, width, height);
    // Fixed along the video edge, with space for the firmware corner buttons.
    float start = fullscreen ? 108 : 20;
    float progress_start = start + 74;
    float end = width - (fullscreen ? 176 : 76);
    rect(watch->FindChild("control_play"), start, height - 74, 52, 52, width, height);
    rect(watch->FindChild("control_fullscreen"), end, height - 74, 52, 52, width, height);
    rect(watch->FindChild("progress"), progress_start, height - 48, end - progress_start - 20, 12, width, height);
    rect(watch->FindChild("player_time"), progress_start, height - 88, end - progress_start - 20, 28, width, height);
    rect(watch->FindChild("player_live"), (width - 150) / 2, height - 85, 150, 38, width, height);
    rect(watch->FindChild("player_status"), 24, 36, width - 48, 72, width, height);
}

void set_fullscreen(bool enabled) {
    reset_watch_pager();
    // Reparent only from the main tick, after native event routing finishes.
    if (watch) fullscreen_request = enabled ? 1 : -1;
}

void apply_fullscreen(bool enabled) {
    if (!watch) return;
    auto *root = watch->FindChild("watch_root");
    auto *video = watch->FindChild("video");
    auto *slot = watch->FindChild("watch_video_slot");
    auto *parent = enabled ? root : watch->FindChild("watch_details_content");
    int result = slot->SetParent(parent, nullptr, 0);
    if (result < 0) {
        char message[96];
        snprintf(message, sizeof message, "Video fullscreen reparent failed 0x%08x", static_cast<unsigned>(result));
        vt_paf_log(message);
        return;
    }
    slot->SetBehind(watch->FindChild(enabled ? "control_more" : "watch_details_header"));
    fullscreen = enabled;
    set_infobar(!enabled);
    for (int i = 0; i < root->GetChildrenNum(); ++i) {
        auto *child = root->GetChild(i);
        if (child != slot && child != watch->FindChild("control_more") &&
            child != watch->FindChild("control_back")) {
            if (enabled) child->Hide(); else child->Show();
        }
    }
    const float width = enabled ? 960 : 576, height = enabled ? 544 : 324;
    // The slot is top-left anchored in both parents. Video stays centered in
    // that slot; the scroll header keeps its reserved 324px while fullscreen.
    slot->SetSize(width, height, 0);
    slot->SetPos(0, 0, 0);
    slot->Show();
    rect(video, 0, 0, width, height, width, height);
    if (video_surface && video_surface->get()) {
        float frame_width = (*video_surface)->GetWidth(), frame_height = (*video_surface)->GetHeight();
        float scale = width / frame_width;
        if (scale * frame_height > height) scale = height / frame_height;
        rect(watch->FindChild("video_frame"), (width - frame_width * scale) / 2,
            (height - frame_height * scale) / 2, frame_width * scale, frame_height * scale, width, height);
    }
    layout_video_controls(width, height);
    set_controls_visible(controls_visible, false);
    auto texture = plugin->GetTexture(enabled ? "icon_restore" : "icon_fullscreen");
    if (texture.get()) watch->FindChild("icon_control_fullscreen")->SetTexture(texture);
    update_comment_panel();
}

void open_watch(const yt_video_t &video, bool remember_source, PlaybackBookmark bookmark, int local_itag) {
    clear_home_card_author();
    watch_open_video = video;
    watch_open_bookmark = bookmark;
    watch_open_local_itag = local_itag;
    watch_open_remember_source = remember_source;
    watch_open_pending = true;
}

void open_watch_now(const yt_video_t &video, PlaybackBookmark bookmark, int local_itag) {
    cancel_home_pager();
    hold_header_fade();
    if (watch) {
        vt_avatar_clear_watch();
        detach_video();
        close_page("watch"); watch = nullptr;
    }
    watch_local_itag = local_itag;
    selected_video = video;
    ++comment_generation;
    comment_requested = comment_loading = comment_error = comment_replies = comments_newest = false;
    comment_count[0] = comment_count[1] = 0;
    comment_loaded[0] = comment_loaded[1] = false;
    comment_tokens[0][0] = comment_tokens[1][0] = 0;
    related_attempted = local_itag != 0;
    related_failed = false;
    watch_info_needed = watch_details_needed = !local_itag;
    comment_busy_visible = comment_page_busy = false;
    for (int i = 0; i < 2; ++i) if (!comment_items[i]) comment_items[i] = new yt_comment_t[comment_limit];
    memset(&video_actions, 0, sizeof video_actions);
    video_rating_written = false;
    feeds[1].count = 0;
    for (int i = 0; i < VT_PAGED_VIDEO_LIMIT; ++i) { cells[1][i] = nullptr; thumbs[VT_PAGED_VIDEO_LIMIT+i].clear(); }
    watch_entry_until = 0;
    watch = open_page("watch", true);
    if (!watch) { watch_local_itag = 0; vt_paf_log("Watch page creation failed"); return; }
    apply_theme_to_watch();
    show_video_texture(watch->FindChild("video_frame"), intrusive_ptr<graph::Surface>());
    watch->SetActivate(false);
    const char *corners[] = {"control_back", "control_more"};
    for (const char *id : corners) {
        auto *corner = watch->FindChild(id);
        corner->SetActivate(false);
        corner->Hide(common::transition::Type_Reset);
    }
    watch_layout_check = 12;
    watch_layout_trace = 0;
    watch_details_failed = false;
    watch_details_touched = watch_restore_top = false;
    auto *details_list = static_cast<ui::ListView *>(watch->FindChild("watch_details_scroll"));
    details_list->InsertSegment(0, 1);
    details_list->SetSegmentLayoutType(0, ui::ListView::LAYOUT_TYPE_LIST);
    details_list->SetScrollType(ui::ListView::SCROLL_TYPE_VERTICAL);
    details_list->SetEventCallback(ui::ListView::CB_LIST_VIEW_DRAG_START, details_drag);
    details_list->SetSegmentHeader(0, watch->FindChild("watch_details_content"), false, false);
    plugin->PageInactivate("main");
    // Keep the previous page behind the incoming scene, as BHBB does.
    home->Show();
    fullscreen = comments = false;
    vt_watch_pager_reset(&watch_pager,0);
    watch_tab_pending=-1;
    fullscreen_request = 0;
    controls_visible = true;
    video_failed = video_busy_visible = false;
    last_video_frame_at = 0;
    indicator(watch, "video_busy", false);
    set_infobar(true);
    video_logged = false;
    layout_video_controls(576, 324);
    label(watch, "watch_title", video.title);
    label(watch, "watch_channel", video.channel);
    if (!local_itag) vt_avatar_bind(watch->FindChild("watch_avatar"), video.avatar_url, &video, VT_AVATAR_WATCH);
    label(watch, "watch_meta", "");
    char stats[192]; snprintf(stats, sizeof stats, "%s%s%s", video.views,
        video.views[0] && video.published[0] ? "  " : "", video.published);
    label(watch, "watch_description_stats", local_itag ? "" : stats);
    label(watch, "watch_description", "");
    label(watch, "watch_details_retry", vt_str(S_RETRY_DETAILS));
    watch->FindChild("watch_details_retry")->Hide();
    watch->FindChild("watch_details_retry")->SetActivate(false);
    bind(watch, "watch_details_retry", 236);
    bind(watch, "open_channel", channel_open_author);
    label(watch, "control_back", vt_str(S_BACK));
    update_subscription_channel(media_subscription, local_itag ? "" : video.channel_id, true);
    if (!local_itag) paint_subscription(watch, media_subscription, false);
    label(watch, "watch_suggested", vt_str(S_SUGGESTED));
    label(watch, "watch_comments", vt_str(S_COMMENTS));
    for (const char *id:{"watch_tabs_backdrop","watch_tabs_background","watch_tabs_shadow_suggested",
                          "watch_tabs_shadow_comments","watch_tabs_motion_shadow_left",
                          "watch_tabs_motion_shadow_right","watch_tab_selected"})
        watch->FindChild(id)->SetActivate(false);
    // Native zero-range ListViews provide scissor rectangles for each moving
    // header. The nested lists retain their independent vertical scroll state.
    const char *viewports[]={"watch_side_viewport","watch_tabs_viewport"};
    const char *headers[]={"watch_side_content","watch_tabs"};
    for (int i=0;i<2;++i) {
        auto *viewport=static_cast<ui::ListView *>(watch->FindChild(viewports[i]));
        viewport->InsertSegment(0,1);
        viewport->SetSegmentLayoutType(0,ui::ListView::LAYOUT_TYPE_LIST);
        viewport->SetScrollType(ui::ListView::SCROLL_TYPE_HORIZONTAL);
        viewport->SetSegmentHeader(0,watch->FindChild(headers[i]),false,false);
    }
    label(watch, "comments_empty", "");
    label(watch, "comment_back", vt_str(S_BACK_TO_COMMENTS));
    bind(watch, "control_fullscreen", 200);
    bind_corner(watch, "control_back", 201);
    bind(watch, "control_play", 202);
    bind_corner(watch, "control_more", 203);
    bind(watch, "video_tap", 209);
    bind(watch, "control_subscribe", 208);
    bind(watch, "control_subscription_status", subscription_status_action);
    bind(watch, "control_notification", notification_action);
    bind(watch, "watch_suggested", 204);
    bind(watch, "watch_comments", 205);
    bind(watch, "control_like", 210);
    bind(watch, "control_dislike", 211);
    bind(watch, "control_share", 212);
    bind(watch, "control_download", 213);
    bind(watch, "player_live", 544);
    watch->FindChild("player_live")->Hide();
    watch->FindChild("player_live")->SetActivate(false);
    vt_live_badge_reset(&live_badge);
    vt_live_clock_reset(&live_clock);
    live_controls_dvr = false;
    live_badge_kind = 0;
    broadcast_retry_at = 0;
    label(watch, "open_original_video", vt_str(S_OPEN_ORIGINAL));
    bind(watch, "open_original_video", open_original_action);
    bind(watch, "comment_sort", 220);
    bind(watch, "comment_retry_button", 221);
    label(watch, "comment_retry_button", vt_str(S_RETRY));
    bind(watch, "comment_back", 222);
    for (int i = 0; i < 2; ++i) {
        auto *list = comment_list(i);
        list->InsertSegment(0, 1);
        list->SetSegmentLayoutType(0, ui::ListView::LAYOUT_TYPE_LIST_VARIABLE);
        list->SetCellSizeDefault(0, math::v4(366, 156));
        list->SetScrollType(ui::ListView::SCROLL_TYPE_VERTICAL);
        list->SetItemFactory(new CommentFactory(i));
        list->SetSegmentHeader(0, watch->FindChild(i?"watch_reply_header":"watch_comment_header"), false, false);
    }
    if (local_itag) {
        auto *header = watch->FindChild("watch_details_header");
        header->SetSize(576, 108, 0);
        watch->FindChild("watch_title")->SetPos(-1, 23, 0);
        watch->FindChild("watch_channel")->SetPos(-72, -23, 0);
        watch->FindChild("watch_avatar")->SetPos(-242, -23, 0);
        for (const char *id : {"control_like", "control_dislike", "control_share", "control_download", "download_status",
                "control_subscribe", "control_subscription_status", "control_notification", "open_channel", "watch_meta", "watch_description_stats"}) {
            auto *widget = watch->FindChild(id);
            widget->SetActivate(false);
            widget->Hide();
        }
        watch->FindChild("watch_comment_header")->SetSize(366, 78, 0);
        watch->FindChild("suggested_empty")->SetSize(320, 40, 0);
        watch->FindChild("suggested_empty")->SetPos(0, 146, 0);
        label(watch, "suggested_empty", vt_str(S_NOT_APPLICABLE));
        label(watch, "comments_empty", vt_str(S_NO_SAVED_COMMENTS));
        comment_loaded[0] = true;
    }
    for (auto &part:watch_tab_backgrounds) {
        auto *widget=watch->FindChild(part.id);
        part.plane=widget?static_cast<graph::PlaneObj *>(widget->GetDrawObj(ui::Plane::OBJ_PLANE)):nullptr;
    }
    indicator(watch, "comments_busy", false);
    indicator(watch, "comments_more_busy", false);
    update_comment_panel();
    auto *progress = static_cast<ui::ProgressBarTouch *>(watch->FindChild("progress"));
    progress->SetEventCallback(ui::ProgressBarTouch::CB_PROGRESSBAR_DRAG_BEGIN, seek_event);
    progress->SetEventCallback(ui::ProgressBarTouch::CB_PROGRESSBAR_DRAG_END, seek_event);
    progress->SetMaxValue(1000);
    progress->SetValue(0);
    populate(static_cast<ui::ListView *>(watch->FindChild("suggested_list")), 1);
    watch->FindChild("suggested_inset")->SetActivate(false);
    static_cast<ui::ListView *>(watch->FindChild("suggested_list"))->SetSegmentHeader(
        0,watch->FindChild("suggested_inset"),false,false);
    label(watch, "player_status", "");
    loading(watch, "video_busy", video_busy_visible, true);
    PbRequest request = {}; request.kind = PB_OPEN; request.video = video; request.local_itag = local_itag;
    request.position = bookmark.position;
    request.option = bookmark.paused;
    queued = request; has_queued = true;
    if (job && !mutation(job)) { pb_cancel(); discard_result = true; }
    update_video_actions();
    watch_entry_until = sceKernelGetProcessTimeWide() + page_transition_us;
    vt_paf_log(local_itag ? "Watch page created; opening saved MP4" : "Watch page created; resolving stream");
}

void action_icon(const char *widget, const char *texture, bool selected) {
    auto *watch=media_page();
    char id[64]; snprintf(id, sizeof id, "%s%s", texture, selected ? "_selected" : "");
    watch->FindChild(widget)->SetTexture(plugin->GetTexture(id));
}

void update_video_actions() {
    auto *watch=media_page();
    if (!watch || watch_local_itag) return;
    action_icon("icon_like", "icon_like", video_actions.rating == YT_RATING_LIKE);
    action_icon("icon_dislike", "icon_dislike", video_actions.rating == YT_RATING_DISLIKE);
    action_icon("icon_share", "icon_share", share_dialog);
    label(watch, "like_count", video_actions.likes);
    label(watch, "dislike_count", video_actions.dislikes);
    if (shorts_visible) {
        action_icon("icon_message","icon_message",comments);
        return;
    }
    VtDownloadStatus status; vt_download_status(&status);
    bool current = !strcmp(status.video_id, selected_video.video_id);
    action_icon("icon_download", "icon_download", current &&
        (status.state == VT_DOWNLOAD_RUNNING || status.state == VT_DOWNLOAD_DONE));
    char progress[32] = "";
    if (current && status.state == VT_DOWNLOAD_RUNNING) {
        if (status.total) snprintf(progress, sizeof progress, "%u%%", (unsigned)(status.received * 100 / status.total));
        else snprintf(progress, sizeof progress, "%.1f MB", status.received / 1048576.0);
    } else if (current && status.state == VT_DOWNLOAD_DONE) snprintf(progress, sizeof progress, "%s", vt_str(S_DOWNLOAD_SAVED_SHORT));
    label(watch, "download_status", progress);
}

void rate_video(int rating) {
    auto *watch=media_page();
    if (!watch) return;
    if (!logged_in) { menu(vt_str(S_RATE_VIDEO), vt_str(S_SIGNIN_TO_RATE), vt_str(S_SIGN_IN), 403); return; }
    // Preserve queued media opens and account writes; repeated taps cannot
    // cancel a write that YouTube may already have accepted.
    if (video_pending() || mutation(job) || (has_queued && mutation(queued.kind))) return;
    int desired = video_actions.rating_known && video_actions.rating == rating ? YT_RATING_NONE : rating;
    fetch(PB_RATE, selected_video.video_id, desired);
}

void share_closed(int result) {
    share_dialog = false;
    if (share_parent) share_parent->SetActivate(true);
    share_parent = nullptr;
    if (watch) set_controls_visible(controls_before_share);
    set_infobar(!fullscreen);
    update_video_actions();
    if (result < 0) notice(vt_str(S_SHARE), vt_str(S_ERR_SHARE_DIALOG));
}

void share_open_browser() {
    if (!yt_video_id_valid(selected_video.video_id)) return;
    char uri[128]; snprintf(uri, sizeof uri, "webmodal: https://www.youtube.com/watch?v=%s", selected_video.video_id);
    bool resume = false;
    if (!media_busy() && pb_player()) {
        VtDecoderPlayerStatus status; vt_decoder_get_status(pb_player(), &status);
        resume = !status.paused;
        pb_pause(1);
    }
    int result = sceAppMgrLaunchAppByUri(0x20000, uri);
    if (result < 0) {
        if (resume && !media_busy() && pb_player()) pb_pause(0);
        char message[160]; snprintf(message, sizeof message, vt_str(S_ERR_BROWSER), static_cast<unsigned>(result));
        notice(vt_str(S_SHARE), message);
    }
}

void share_video() {
    auto *watch=media_page();
    if (!watch || vt_dialog_active() || !yt_video_id_valid(selected_video.video_id)) return;
    intrusive_ptr<graph::Surface> image;
    image = new graph::Surface(gutil::GetDefaultSurfacePool(),
        270, 270, ImageMode_RGBA8888, ImageOrder_Linear, 1, 1, false);
    if (!image.get()) { notice(vt_str(S_SHARE), vt_str(S_ERR_QR)); return; }
    auto *pixels = static_cast<uint8_t *>(image->Lock());
    int result = pixels ? yt_share_qr(selected_video.video_id, pixels, 270, image->GetStride(0)) : -1;
    if (pixels) image->Unlock();
    if (result < 0) { notice(vt_str(S_SHARE), vt_str(S_ERR_QR)); return; }
    image->TexFlush();
    char body[400]; snprintf(body, sizeof body, vt_str(S_SHARE_QR_BODY),
        selected_video.title, selected_video.video_id);
    if (!vt_dialog_open(plugin, vt_str(S_SHARE_VIDEO), body, share_closed)) return;
    vt_dialog_qr(image, "YouTube", body);
    vt_dialog_action(vt_str(S_OPEN_IN_BROWSER), share_open_browser);
    share_dialog = true; share_parent = watch;
    controls_before_share = controls_visible;
    watch->SetActivate(false); set_controls_visible(false); set_infobar(true);
    update_video_actions();
}

void confirm_download_closed(int result) {
    if (cancel_download_parent) cancel_download_parent->SetActivate(true);
    cancel_download_parent = nullptr;
    if (watch) set_controls_visible(controls_before_download_dialog);
    set_infobar(!fullscreen);
    if (result == 1) vt_download_cancel_generation(cancel_download_generation);
    else if (result < 0) notice(vt_str(S_DOWNLOAD), vt_str(S_ERR_CONFIRM_DIALOG));
    cancel_download_generation = 0;
}

void download_options(bool current_video) {
    VtMp3DownloadStatus mp3_status; vt_mp3_download_status(&mp3_status);
    if (mp3_status.state == VT_MP3_DL_DOWNLOADING || mp3_status.state == VT_MP3_DL_CONVERTING) {
        char body[448];
        if (mp3_status.state == VT_MP3_DL_CONVERTING) {
            snprintf(body, sizeof body, vt_str(S_DOWNLOAD_CONVERTING), mp3_status.title);
        } else if (mp3_status.total) {
            snprintf(body, sizeof body, vt_str(S_DOWNLOAD_PROGRESS),
                mp3_status.title, mp3_status.received / 1048576.0, mp3_status.total / 1048576.0);
        } else {
            snprintf(body, sizeof body, vt_str(S_DOWNLOAD_PROGRESS_UNKNOWN),
                mp3_status.title, mp3_status.received / 1048576.0);
        }
        menu(vt_str(S_DOWNLOAD_STOP_TITLE), body, vt_str(S_DOWNLOAD_KEEP), 499,
             vt_str(S_DOWNLOAD_STOP), 821);
        return;
    }
    if (watch && !strcmp(mp3_status.video_id, selected_video.video_id) && mp3_status.state == VT_MP3_DL_DONE) {
        menu(vt_str(S_DOWNLOAD_SAVED), mp3_status.path, vt_str(S_DONE), 499);
        return;
    }
    VtDownloadStatus status; vt_download_status(&status);
    if (status.state == VT_DOWNLOAD_RUNNING) {
        char body[448];
        if (status.total) snprintf(body, sizeof body, vt_str(S_DOWNLOAD_PROGRESS),
            status.title, status.received / 1048576.0, status.total / 1048576.0);
        else snprintf(body, sizeof body, vt_str(S_DOWNLOAD_PROGRESS_UNKNOWN),
            status.title, status.received / 1048576.0);
        const char *title = vt_str(S_DOWNLOAD_STOP_TITLE);
        if (vt_dialog_active()) return;
        cancel_download_generation = status.generation;
        if (vt_dialog_confirm(plugin, title, body, vt_str(S_DOWNLOAD_STOP),
                              vt_str(S_DOWNLOAD_KEEP), confirm_download_closed)) {
            cancel_download_parent = watch ? watch : home;
            cancel_download_parent->SetActivate(false);
            controls_before_download_dialog = controls_visible;
            if (watch) set_controls_visible(false);
            set_infobar(true);
        } else menu(title, body, vt_str(S_DOWNLOAD_KEEP), 499,
            vt_str(S_DOWNLOAD_STOP), 820);
        return;
    }
    if (!current_video || (watch && !strcmp(status.video_id, selected_video.video_id) && status.state == VT_DOWNLOAD_DONE)) {
        if (status.state == VT_DOWNLOAD_DONE) menu(vt_str(S_DOWNLOAD_SAVED), status.path, vt_str(S_DONE), 499);
        else if (status.state == VT_DOWNLOAD_FAILED) menu(vt_str(S_DOWNLOAD_FAILED), status.error, vt_str(S_DONE), 499);
        else menu(vt_str(S_DOWNLOADS), vt_str(S_DOWNLOADS_LOCATION), vt_str(S_DONE), 499);
        return;
    }
    if (!watch || video_pending() || mutation(job) || (has_queued && mutation(queued.kind))) return;
    const yt_stream_t *stream = pb_stream_info();
    if (strcmp(stream->video_id, selected_video.video_id) || stream->is_live || !stream->format_count) {
        menu(vt_str(S_DOWNLOAD), vt_str(S_NO_DOWNLOAD), vt_str(S_DONE), 499); return;
    }
    VtSettingChoice choices[YT_FORMATS_MAX + 1]; char names[YT_FORMATS_MAX + 1][64];
    unsigned count = 0;
    choices[count] = {vt_str(S_DOWNLOAD_MP3), 810}; ++count;
    for (int i = 0; i < stream->format_count && i < YT_FORMATS_MAX; ++i) {
        if (stream->formats[i].content_length > 0) snprintf(names[count], sizeof names[count], "%dp MP4 / %.1f MB",
            stream->formats[i].height, stream->formats[i].content_length / 1048576.0);
        else snprintf(names[count], sizeof names[count], "%dp MP4", stream->formats[i].height);
        choices[count] = {names[count], 800 + i}; ++count;
    }
    const char *title = vt_str(S_DOWNLOAD_TITLE);
    const char *description = vt_str(S_DOWNLOAD_BODY);
    if (count > 1) native_picker(title, description, vt_str(S_ROW_QUALITY), choices, count);
    else native_choices(title, description, choices, count);
}

void seek_event(int32_t type, ui::Handler *, ui::Event *, void *) {
    if (!watch) return;
    if (media_busy()) return;
    if (pb_stream_info()->is_live) {
        if (type == ui::ProgressBarTouch::CB_PROGRESSBAR_DRAG_BEGIN) {
            seeking = pb_live_window(&live_drag_window) != 0;
        } else if (seeking) {
            seeking = false;
            auto *progress = static_cast<ui::ProgressBarTouch *>(watch->FindChild("progress"));
            const float fraction = progress->GetValue() / 1000.0f;
            queued = {};
            queued.kind = fraction >= 1.0f ? PB_LIVE_EDGE : PB_SEEK;
            queued.option = queued.kind == PB_SEEK ? PB_SEEK_LIVE : 0;
            queued.position = vt_live_window_target(&live_drag_window, fraction);
            queued.video = selected_video;
            has_queued = true;
            if (job && !mutation(job)) { pb_cancel(); discard_result = true; }
        }
        return;
    }
    if (type == ui::ProgressBarTouch::CB_PROGRESSBAR_DRAG_BEGIN) seeking = true;
    else {
        seeking = false;
        if (media_busy()) return;
        VtDecoderPlayerStatus status; vt_decoder_get_status(pb_player(), &status);
        if (!status.duration_ms) return;
        auto *progress = static_cast<ui::ProgressBarTouch *>(watch->FindChild("progress"));
        queued = {}; queued.kind = PB_SEEK;
        queued.position = static_cast<uint64_t>(progress->GetValue() * status.duration_ms / 1000.0f);
        has_queued = true;
        if (job == PB_THUMB || job == PB_AVATAR || job == PB_COMMENTS || job == PB_DETAILS ||
            job == PB_VIDEO_INFO || job == PB_RELATED || job == PB_SUBSCRIPTION_STATE) {
            pb_cancel(); discard_result = true;
        }
    }
}

void paint_broadcast_alpha(ui::Widget *button, const unsigned char alpha[3]) {
    // PAF composites these planes in order. Keep the first image opaque and
    // dissolve the second over it, then dissolve gray over both. Making both
    // red layers half-transparent would darken their shared background.
    const unsigned live = unsigned(alpha[0]) + alpha[1];
    button->FindChild("player_live_on")->SetMetaAlpha(1.0f);
    button->FindChild("player_live_pulse")->SetMetaAlpha(live ? alpha[1] / float(live) : 0.0f);
    button->FindChild("player_live_behind")->SetMetaAlpha(alpha[2] / 255.0f);
}

void update_broadcast_controls(const VtDecoderPlayerStatus *status, uint64_t now) {
    if (!watch || watch_local_itag) return;
    // The worker owns stream metadata while opening/reopening a source.
    const auto *stream = video_request(job) || job == PB_STOP ? nullptr : pb_stream_info();
    const bool known = stream && !strcmp(stream->video_id, selected_video.video_id);
    const bool upcoming = known ? stream->is_upcoming != 0 :
        selected_video.broadcast == YT_BROADCAST_UPCOMING || selected_video.broadcast == YT_BROADCAST_UPCOMING_PREMIERE;
    const bool live = known ? stream->is_live != 0 : selected_video.broadcast != YT_BROADCAST_NONE && !upcoming;
    auto *button = watch->FindChild("player_live");
    if (!live && !upcoming) {
        button->Hide(); button->SetActivate(false);
        watch->FindChild("player_time")->Show();
        watch->FindChild("progress")->Show();
        watch->FindChild("progress")->SetActivate(true);
        return;
    }
    const bool premiere = (known && stream->is_premiere) || selected_video.broadcast == YT_BROADCAST_PREMIERE ||
        selected_video.broadcast == YT_BROADCAST_UPCOMING_PREMIERE;
    const int kind = premiere ? 2 : 1;
    const char *ids[] = {"player_live_on", "player_live_pulse", "player_live_behind"};
    if (live_badge_kind != kind) {
        for (int i = 0; i < 3; ++i) {
            char texture[32]; snprintf(texture, sizeof texture, "icon_%s%d", premiere ? "premiere" : "live", i + 1);
            auto *plane = button->FindChild(ids[i]);
            plane->SetTexture(plugin->GetTexture(texture));
            plane->SetSize(premiere ? 132 : 100, 38, 0);
            plane->SetActivate(false);
        }
        live_badge_kind = kind;
    }
    VtLiveWindow window = {};
    const bool dvr = known ? live && pb_live_window(&window) : live_controls_dvr;
    if (known) live_controls_dvr = dvr;
    const bool seekable = dvr && status && known;
    const uint64_t position = seekable ? vt_live_clock_position(&live_clock, &window, status->position_ms,
        video_uploaded && status->frames_shown > 0) : 0;
    unsigned char alpha[3] = {0, 0, 255};
    if (seekable) vt_live_badge_update_window(&live_badge, now, status->position_ms, video_uploaded,
        window.edge_ms > position ? window.edge_ms - position : 0, alpha);
    else if (!upcoming) vt_live_badge_update(&live_badge, now, status ? status->position_ms : live_badge.position_ms,
        status && video_uploaded, alpha);
    else live_badge.gray = 1;
    paint_broadcast_alpha(button, alpha);
    button->SetActivate(live && status && !video_pending());
    button->SetPos(0, (dvr ? 66.0f : 42.0f) - (fullscreen ? 544 : 324) * .5f, 0);
    button->Show();
    label(watch, "player_time", "");
    watch->FindChild("player_time")->Hide();
    auto *progress = static_cast<ui::ProgressBarTouch *>(watch->FindChild("progress"));
    if (dvr) progress->Show(); else progress->Hide();
    if (!seeking && seekable) progress->SetValue(1000 * vt_live_window_fraction(&window, position));
    progress->SetActivate(seekable && !video_pending());
}

} // namespace vt_probe
