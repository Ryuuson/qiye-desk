#pragma once
#include "VoiceReminder.h"

namespace qiye {
enum class Fact : uint8_t { Focus, Tasks, Pet, Computer, Job, Weather, Today, Tomorrow, AfterTomorrow, None };

// Reuse the task parser's token matching for both Vosk spacing and cloud punctuation.
// Match a whole request so a general chat mentioning a task or the weather stays in chat.
inline Fact parseVoiceFact(const char *text) {
    using namespace reminder_words;
    const char *at=skipPause(text);
    if (take(at,"请问") || take(at,"请")) at=skipPause(at);
    if (take(at,"帮我") || take(at,"给我")) at=skipPause(at);
    if (take(at,"查一下") || take(at,"查询") || take(at,"看看") || take(at,"查")) at=skipPause(at);
    struct Phrase { Fact fact; const char *value; };
    static const Phrase phrases[]={
        {Fact::Focus,"今日专注"}, {Fact::Focus,"今天专注了多久"}, {Fact::Focus,"我今天专注了多久"},
        {Fact::Focus,"今天专注了多长时间"}, {Fact::Focus,"专注时间"}, {Fact::Focus,"专注还剩多久"},
        {Fact::Tasks,"待办"}, {Fact::Tasks,"待办事项"}, {Fact::Tasks,"还有几个待办"},
        {Fact::Tasks,"还有几件待办"}, {Fact::Tasks,"还有多少待办"}, {Fact::Tasks,"还有几件事没做"},
        {Fact::Pet,"奶蛙心情"}, {Fact::Pet,"奶蛙的心情"}, {Fact::Pet,"奶蛙心情怎么样"},
        {Fact::Pet,"我们认识多久了"}, {Fact::Pet,"我们见面几天了"},
        {Fact::Computer,"电脑负载"}, {Fact::Computer,"电脑状态"}, {Fact::Computer,"电脑忙吗"},
        {Fact::Computer,"电脑现在忙吗"}, {Fact::Computer,"内存占用"},
        {Fact::Job,"电脑任务"}, {Fact::Job,"任务进度"}, {Fact::Job,"工作台状态"},
        {Fact::Job,"电脑任务完成了吗"}, {Fact::Job,"编译完了吗"},
        {Fact::Weather,"天气"}, {Fact::Weather,"杭州天气"}, {Fact::Weather,"杭州的天气"},
        {Fact::Weather,"杭州现在天气如何"}, {Fact::Weather,"杭州天气怎么样"},
        {Fact::Weather,"今天天气怎么样"}, {Fact::Weather,"现在杭州多少度"},
        {Fact::Today,"今天会下雨吗"}, {Fact::Today,"今天要带伞吗"}, {Fact::Today,"出门要带伞吗"},
        {Fact::Today,"杭州天气预报"}, {Fact::Today,"天气预报"},
        {Fact::Tomorrow,"明天天气"}, {Fact::Tomorrow,"明天天气怎么样"}, {Fact::Tomorrow,"明天杭州天气"},
        {Fact::Tomorrow,"明天杭州天气怎么样"}, {Fact::Tomorrow,"杭州明天天气怎么样"},
        {Fact::Tomorrow,"明天会下雨吗"}, {Fact::Tomorrow,"明天要带伞吗"}, {Fact::Tomorrow,"明天需要带伞吗"},
        {Fact::AfterTomorrow,"后天天气"}, {Fact::AfterTomorrow,"后天天气怎么样"},
        {Fact::AfterTomorrow,"后天杭州天气"}, {Fact::AfterTomorrow,"后天会下雨吗"}, {Fact::AfterTomorrow,"后天要带伞吗"}
    };
    for (auto &phrase:phrases) {
        const char *candidate=at;
        if (take(candidate,phrase.value) && !*skipPause(candidate)) return phrase.fact;
    }
    return Fact::None;
}
}
