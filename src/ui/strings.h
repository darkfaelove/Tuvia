/* Tuvia — user-facing text. English is the base; Traditional and Simplified
 * Chinese are complete. Other languages come from contributors, each set
 * proofread by its contributor, in resource/locale/<lang>.xml.
 *
 * Every string the app puts on screen goes through vt_str(). Log lines do
 * NOT: they are developer-facing and stay as they are. Neither do the unit
 * words in parse.c's age_minutes() — those read YouTube's own output and have
 * to follow the region's hl, not the interface language.
 *
 * The text lives in resource/locale/<lang>.xml, one BHBB-style string set per
 * language (<string src="..." id="msg_..."/>), compiled into the RCO's string
 * table and read through PAF at startup (strings_table.c). The keys and their
 * order are the enum below; S_RETRY is id "msg_retry". A missing entry falls
 * back to English, so a set does not have to be finished to be offered: any
 * language with at least one string of its own is in the language list
 * (vt_lang_available). A system locale with no set of its own points at
 * en.xml, and text identical to English is not stored, so it is not offered.
 * tests/test_paf_strings.py checks that English and both Chinese sets are
 * complete and every set keeps the English printf conversions;
 * tools/strings_xml.py keeps strings_en.c in step with en.xml. */
#ifndef VITUBE_UI_STRINGS_H
#define VITUBE_UI_STRINGS_H

#include <stdint.h>

typedef enum {
    VT_LANG_AUTO = 0, /* follow the region's hl */
    VT_LANG_DE,
    VT_LANG_EN,
    /* Append only: lang.txt stores the choice as its index, one digit. */
    VT_LANG_ES,
    VT_LANG_PT, /* Brazilian Portuguese — the variant YouTube's "pt" is */
    VT_LANG_IT,
    VT_LANG_FR,
    VT_LANG_ZH_TW,
    VT_LANG_ZH_CN,
    VT_LANG_CHOICE_COUNT
} VtLangChoice;

/* Reads the stored choice. Call once at startup, after yt_region_load():
 * VT_LANG_AUTO resolves against the region. */
void vt_lang_load(void);
/* The stored choice, read without changing anything: usable before the
 * runtime is up (the framework's font locale is chosen from it). */
VtLangChoice vt_lang_stored(void);
/* The catalogue language for a YouTube hl ("zh-TW", "de", ...). */
VtLangChoice vt_lang_for_hl(const char *hl);
VtLangChoice vt_lang_choice(void);
void vt_lang_set_choice(VtLangChoice choice);
const char *vt_lang_label(VtLangChoice choice);
/* What the app is actually speaking right now, as that language's own name
 * ("Deutsch", "English", "Español", ...). Shown beside the Automatic entry
 * so that choice is not a promise the user has to go and verify somewhere
 * else. */
const char *vt_lang_effective_label(void);
VtLangChoice vt_lang_effective(void);
/* AUTO, English, or a language with at least one string of its own. Only
 * these are offered in the language list; anything else reads as English.
 * Entries a set lacks fall back to English one by one. */
int vt_lang_available(VtLangChoice lang);

typedef enum {
    /* --- app-wide -------------------------------------------------------- */
    S_RETRY,
    S_DONE,
    S_CANCEL,
    S_BACK,
    S_EXIT,
    S_CLEAR_DATA,
    S_CLEAR_DATA_CONFIRM,
    S_ERR_CLEAR_DATA,
    S_REFRESH,
    S_APP_HINT,
    S_UNABLE_TO_LOAD,
    S_UNABLE_TO_LOAD_DOT,
    S_STARTUP_FAILED,
    S_ERR_NET_INIT,
    S_ERR_NETWORK_WORKER,
    S_ERR_REQUEST,
    S_ERR_DIALOG_UNAVAILABLE,
    S_ERR_CONFIRM_DIALOG,
    S_ERR_TRANSPORT,
    S_ERR_HTTP,
    S_ERR_EMPTY_RESPONSE,
    S_ERR_NO_STREAM_DATA,

    /* --- navigation and home --------------------------------------------- */
    S_TAB_HOME,
    S_NAV_SHORTS,
    S_TAB_SUBS,
    S_NAV_ACCOUNT,
    S_TAB_SEARCH,
    S_TAB_MORE,
    S_HISTORY,
    S_CAT_ALL,
    S_CAT_NEWS,
    S_CAT_PODCASTS,
    S_CAT_MUSIC,
    S_CAT_LIVE,
    S_ERR_LOAD_VIDEOS,
    S_EMPTY_HOME,
    S_EMPTY_HISTORY,
    S_ERR_HISTORY_LOAD,
    S_ERR_HISTORY_PAGE,

    /* --- search ---------------------------------------------------------- */
    S_NO_RECENT_SEARCHES,
    S_ERR_READ_SEARCH,
    S_ENTER_SEARCH,
    S_SEARCH_FILTERS,
    S_SEARCH_RESULT_TYPE,
    S_FILTER_ALL,
    S_FILTER_VIDEOS,
    S_FILTER_CHANNELS,
    S_PLAYLIST,
    S_ERR_SEARCH_PAGE,
    S_ERR_SEARCH_LOAD,
    S_NO_RESULTS,

    /* --- subscriptions and channels -------------------------------------- */
    S_SUBSCRIBE,
    S_SUBSCRIBED,
    S_UNSUBSCRIBE,
    S_UNSUBSCRIBE_FROM,
    S_UNSUBSCRIBE_THIS,
    S_SIGNIN_TO_SUBSCRIBE,
    S_SUBSCRIPTIONS,
    S_SIGNIN_FOR_SUBS,
    S_NOTIFICATIONS,
    S_NOTIFY_FREQUENCY,
    S_NOTIFY_ALL,
    S_NOTIFY_PERSONALIZED,
    S_NOTIFY_NONE,
    S_CHANNEL,
    S_CHANNEL_TAB_VIDEOS,
    S_CHANNEL_TAB_POSTS,
    S_CHANNEL_TAB_INFO,
    S_PLAYLISTS,
    S_DESCRIPTION,
    S_NO_VIDEOS,
    S_NO_SHORTS,
    S_NO_PLAYLISTS,
    S_NO_POSTS,
    S_NO_CHANNEL_DESCRIPTION,
    S_ERR_CHANNEL_FOR_VIDEO,
    S_ERR_FIND_CHANNEL,
    S_ERR_PLAYLISTS_TAB,
    S_ERR_IMAGE_LOAD,

    /* --- personal page and saved library --------------------------------- */
    S_MY_CHANNEL,
    S_DOWNLOADS,
    S_NO_CHANNEL,
    S_SIGNIN_FOR_PLAYLISTS,
    S_EMPTY_DOWNLOADS,
    S_EMPTY_PLAYLIST,
    S_EMPTY_SAVED_PLAYLISTS,

    /* --- sign in --------------------------------------------------------- */
    S_SIGN_IN,
    S_SIGN_OUT,
    S_SIGN_OUT_CONFIRM,
    S_SIGNIN_QR,
    S_SIGNIN_CODE,
    S_SIGNIN_OK,
    S_SIGNIN_TOKEN_FAILED,
    S_SIGNIN_EXPIRED,
    S_ERR_SIGNIN_DIALOG,
    S_ERR_AUTH_REFRESH,

    /* --- watch page and comments ----------------------------------------- */
    S_SUGGESTED,
    S_COMMENTS,
    S_SORT_TOP,
    S_SORT_NEWEST,
    S_BACK_TO_COMMENTS,
    S_COMMENT_LIKES,
    S_COMMENT_REPLIES,
    S_VIEW_REPLIES,
    S_NO_REPLIES,
    S_NO_COMMENTS,
    S_NO_SAVED_COMMENTS,
    S_COMMENT_SHORTENED,
    S_YOUTUBE_USER,
    S_ERR_COMMENTS_HTTP,
    S_ERR_NO_NEWEST,
    S_RETRY_DETAILS,
    S_ERR_DETAILS,
    S_NO_DESCRIPTION,
    S_DESCRIPTION_UNAVAILABLE,
    S_DESCRIPTION_SHORTENED,
    S_ERR_RECOMMENDATIONS,
    S_NOT_APPLICABLE,
    S_OPEN_ORIGINAL,
    S_RATE_VIDEO,
    S_SIGNIN_TO_RATE,
    S_RATING_NOT_SAVED,
    S_ERR_RATE_SIGNIN,
    S_ERR_RATE_HTTP,
    S_SHARE,
    S_SHARE_VIDEO,
    S_SHARE_QR_BODY,
    S_OPEN_IN_BROWSER,
    S_ERR_SHARE_DIALOG,
    S_ERR_BROWSER,
    S_ERR_QR,

    /* --- playback -------------------------------------------------------- */
    S_QUALITY_TITLE,
    S_ROW_QUALITY,
    S_PLAYBACK,
    S_PLAYBACK_SPEED,
    S_LIVE_NORMAL_SPEED,
    S_NO_MORE_RESOLUTIONS,
    S_LIVE_QUALITY,
    S_ERR_SWITCH_QUALITY,
    S_PLAYBACK_REQUEST_FAILED,
    S_RETRY_VIDEO,
    S_PLAYBACK_FAILED,
    S_FINISHED,
    S_ERR_VIDEO_IMAGE,
    S_ERR_IMAGE_LAYOUT,
    S_ERR_NOT_STARTED,
    S_ERR_SHORTS_SEQUENCE,

    /* --- downloads ------------------------------------------------------- */
    S_DOWNLOAD,
    S_DOWNLOAD_TITLE,
    S_DOWNLOAD_BODY,
    S_DOWNLOAD_PROGRESS,
    S_DOWNLOAD_PROGRESS_UNKNOWN,
    S_DOWNLOAD_STOP_TITLE,
    S_DOWNLOAD_STOP,
    S_DOWNLOAD_KEEP,
    S_DOWNLOAD_SAVED,
    S_DOWNLOAD_SAVED_SHORT,
    S_DOWNLOAD_FAILED,
    S_DOWNLOADS_LOCATION,
    S_NO_DOWNLOAD,
    S_ERR_DOWNLOAD_START,
    S_ERR_OPEN_SAVED,
    S_ERR_ALREADY_SAVED,
    S_ERR_CREATE_DOWNLOAD,
    S_ERR_WRITE,
    S_ERR_DOWNLOAD_HTTP,
    S_ERR_INCOMPLETE,
    S_ERR_FINISH_SAVE,
    S_ERR_DOWNLOAD_WORKER,

    /* --- settings -------------------------------------------------------- */
    S_SETTINGS,
    S_ROW_LANGUAGE,
    S_ROW_REGION,
    S_LANG_AUTOMATIC,
    S_PREF_VIDEO_QUALITY,
    S_PREF_THUMBNAIL_QUALITY,
    S_THUMB_LOW,
    S_THUMB_STANDARD,
    S_THUMB_HIGH,
    S_ABOUT_TITLE,
    S_ABOUT_VIDEO_COUNTS,
    S_ABOUT_VERSION,
    S_DEBUG_MENU,
    S_DEMO_MODE,
    S_OFF,
    S_ON,
    S_ERR_SAVE_PREF,
    S_ERR_SETTINGS_LOADING,
    S_ERR_SETTINGS_OPEN,
    S_ERR_SETTINGS_SHOW,
    S_ERR_SETTINGS_MODULE,
    S_ERR_SETTINGS_LIBC,
    S_ERR_SETTINGS_APPSETTINGS,
    S_PREF_THEME,
    S_THEME_LIGHT,
    S_THEME_DARK,
    S_FILTER_MUSIC,
    S_DOWNLOAD_MP3,
    S_DOWNLOAD_CONVERTING,
    S_ERR_MP3_ENCODE,

    VT_STR_COUNT
} VtStringId;

const char *vt_str(VtStringId id);

/* One language's text for an entry, with neither the AUTO resolution nor the
 * fallback: NULL when `lang` is AUTO or out of range, or when that language
 * has no text for the entry. This is what strings.c and the parity test read. */
const char *vt_str_in(VtLangChoice lang, VtStringId id);
/* "de", "en", "es", ... for log lines and the test's report; "auto" for AUTO. */
const char *vt_lang_code(VtLangChoice lang);
/* The key's id in the RCO string table ("msg_retry"). */
const char *vt_string_id(VtStringId id);
/* Stores one language's text for an entry, read from the RCO string table on
 * the UI thread at startup. Returns 1 when it stored non-empty text; text
 * identical to the English entry is not stored for another language, so a
 * locale that only points at en.xml does not count as translated. */
int vt_strings_install(VtLangChoice lang, VtStringId id, const char *utf8);
/* The same from the UTF-16 text PAF returns. PAF's own Utf16ToUtf8 dropped
 * every string with a non-ASCII character on the device (01.56). */
int vt_strings_install_utf16(VtLangChoice lang, VtStringId id, const uint16_t *text);

#endif
