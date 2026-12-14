// Runs on a PC, from the project folder:
// c++ -std=c++17 -I main/logic test/logic_test.cpp main/logic/*.cpp -o /tmp/logic_test && /tmp/logic_test
#include <cassert>
#include <cstdio>
#include <cstring>
#include "access_list.h"
#include "hold_button.h"
#include "notices.h"
#include "crash_log.h"
#include "mdns_reply.h"
#include "mode_lock.h"
#include "proxy.h"
#include "spam.h"
#include "releases.h"
#include "account_book.h"
#include "auto_modes.h"
#include "floating_limit.h"
#include "irc_masks.h"
#include "irc_modes.h"
#include "irc_text.h"
#include "members.h"
#include "outbox.h"
#include "rate_limits.h"

static void masks() {
    assert(wildcard_match("*!*@*.example", "a!b@Host.EXAMPLE") && !wildcard_match("*!*@host", "a!b@other"));
    assert(mask_is_specific("*!*@bad.example") && mask_is_specific("bot*!*@*"));
    assert(!mask_is_specific("*!*@*") && !mask_is_specific("*!~*@*.*") && !mask_is_specific(""));
    assert(user_host("n!u@h") == "u@h" && user_host("server.example") == "");
    for (const char* trusted : {"*!*@home.example", "*!alice@home.example", "n!*@*.isp.example", "*@10.0.0.7", "*!*@2001:db8::1", "*!*@user/alice"}) assert(mask_names_host(trusted));
    // nicknames and idents are the sender's to choose
    for (const char* open : {"", "*!*@*", "*!alice@*", "alice!*@*", "alice!alice@*.*", "*!~alice@*", "*!*@?*", "*!*@*:*", "alice", "*alice*", "*!alice"}) assert(!mask_names_host(open));
    assert(ban_mask("troll", "~t@bad.example", "host") == "*!*@bad.example");
    assert(ban_mask("troll", "~t@bad.example", "userhost") == "*!~t@bad.example");
    assert(ban_mask("troll", "~t@bad.example", "nick") == "troll!*@*");
    assert(ban_mask("troll", "", "host") == "troll!*@*");           // nothing known about them
    assert(ban_mask("troll", "t@*", "host") == "troll!*@*");        // never a host that matches everybody
    assert(ban_mask("*@bad.example", "", "host") == "*!*@bad.example");
    assert(ban_mask("a!b@c", "x@y", "host") == "a!b@c" && ban_mask("$a:acc", "x@y", "host") == "$a:acc");
    assert(is_channel_name("#chan") && !is_channel_name("chan") && !is_channel_name("#a b") && !is_channel_name("#a,b"));
    assert(is_netsplit_reason("irc.a.net irc.b.net") && is_netsplit_reason("*.net *.split"));
    assert(!is_netsplit_reason("Quit: bye.") && !is_netsplit_reason("see http://a.example/x now.here") && !is_netsplit_reason("a.b c.d e.f"));
}

static void text() {
    int seconds = 0;
    assert(parse_duration("30m", seconds) && seconds == 1800);
    assert(parse_duration("2H", seconds) && seconds == 7200 && parse_duration("7d", seconds) && seconds == 604800);
    for (const char* bad : {"30", "m", "-5m", "0m", "5x", "999999999d", "400d", "spam"}) assert(!parse_duration(bad, seconds));
    assert(format_duration(0) == "0s" && format_duration(65) == "1m 5s" && format_duration(90000) == "1d 1h" && format_duration(3600) == "1h");
    assert(fill_template("+b m:{mask}", "#c", "*!*@h") == "+b m:*!*@h" && fill_template("OP {channel}", "#c") == "OP #c");
    assert(redact_command("!login hunter2") == "!login <hidden>");
    assert(redact_command("MODE #r +sk secret") == "MODE #r +sk <hidden>");
    assert(redact_command("PRIVMSG #c :hello") == "PRIVMSG #c :hello");
    assert(redact_command("!join #secret hunter2") == "!join #secret <hidden>" && redact_command("JOIN #secret hunter2") == "JOIN #secret <hidden>");
    assert(redact_command("!join #open") == "!join #open" && redact_command("please join us now") == "please join us now");
    assert(redact_command("!passwd old-one new-one") == "!passwd <hidden>");
    assert(tag_value("time=2026;account=alice;msgid=1", "account") == "alice" && tag_value("account=bob", "account") == "bob");
    assert(tag_value("draft/account=x;accounts=y", "account") == "" && tag_value("account;x=1", "account") == "" && tag_value("", "account") == "");
    assert((parse_steps("warn, Quiet,nonsense,ban") == std::vector<std::string>{"warn", "quiet", "ban"}));
}

static void modes() {
    ServerSupport s;
    auto c = parse_modes(s, {"+o-v+l", "alice", "bob", "10"});
    assert(c.size() == 3 && c[0].add && c[0].param == "alice" && !c[1].add && c[1].param == "bob" && c[2].param == "10");
    c = parse_modes(s, {"-lk+s", "*"});
    assert(c.size() == 3 && c[0].param.empty() && c[1].mode == 'k' && c[1].param == "*" && c[2].param.empty());
    s.apply({"PREFIX=(qaohv)~&@%+", "CHANMODES=beI,k,fl,imnst"});
    assert(s.mode_for_prefix('~') == 'q' && s.mode_for_prefix('+') == 'v' && s.mode_for_prefix('x') == 0);
    assert(s.max_modes == 3);
    s.apply({"MODES=12"});
    assert(s.max_modes == 12);
    s.apply({"MODES"});
    s.apply({"MODES=500"});
    assert(s.max_modes == 20);
    c = parse_modes(s, {"+qo", "boss", "alice"});
    assert(c[0].param == "boss" && c[1].param == "alice");
}

static void members() {
    MemberList list;
    Member& a = list.add("Alice");
    a.set_mode('o', true);
    a.set_mode('v', true);
    a.set_mode(0, true);
    a.set_userhost("a@h");
    a.set_userhost("");
    assert(list.find("alice") && list.find("ALICE")->is_operator() && std::string(list.find("alice")->userhost) == "a@h");
    list.find("alice")->set_mode('o', false);
    assert(!list.find("alice")->is_operator() && list.find("alice")->has_mode('v'));
    list.add("bob");
    assert(list.add("ALICE").has_mode('v') && list.size() == 2);
    assert(list.rename("alice", "al") && !list.find("alice") && list.find("al"));
    assert(list.remove("al") && !list.remove("al") && list.size() == 1);
    const std::string longer(60, 'n');
    list.add(longer);
    assert(list.find(longer) && list.size() == 2);
    Member& fresh = list.add("new");
    assert(!fresh.settled && !fresh.since);
    for (char mode : std::string("qaohvY")) fresh.set_mode(mode, true); // every rank a server may have
    assert(fresh.has_mode('v') && fresh.has_mode('Y'));
}

static void limits() {
    TokenBucket bucket; // three at once, then one a second
    for (int i = 0; i < 3; i++) assert(bucket.take(1000, 3, 1000));
    assert(!bucket.take(1000, 3, 1000) && !bucket.take(1500, 3, 1000) && bucket.take(2000, 3, 1000) && !bucket.take(2000, 3, 1000));
    assert(bucket.take(2000, 3, 0)); // no pacing

    RateWindow window(8);
    for (int i = 1; i <= 3; i++) assert(window.hit("Host", 100, 10) == i);
    assert(window.hit("host", 109, 10) == 4 && window.hit("host", 115, 10) == 2);
    window.clear("HOST");
    assert(window.hit("host", 115, 10) == 1 && window.hit("host", 115, 0) == 1);
    for (int i = 0; i < 100; i++) window.hit("flood" + std::to_string(i), 200, 10); // far past its size
    assert(window.hit("flood99", 200, 10) == 2);

    ExpiringSet set(2);
    set.add("a", 0, 10);
    set.add("b", 0, 20);
    set.add("c", 0, 30); // "a" ends soonest and makes room
    assert(set.remaining("a", 0) == 0 && set.remaining("b", 5) == 15 && set.remaining("c", 30) == 0);
    set.clear();
    assert(set.remaining("b", 5) == 0);

    LoginGuard guard;
    assert(!guard.failed("web 1.2.3.4", 0, 3, 600, 60) && !guard.failed("web 1.2.3.4", 1, 3, 600, 60));
    assert(!guard.blocked_for("web 1.2.3.4", 1) && guard.failed("web 1.2.3.4", 2, 3, 600, 60));
    assert(guard.blocked_for("web 1.2.3.4", 2) == 60 && !guard.blocked_for("web 5.6.7.8", 2) && !guard.blocked_for("web 1.2.3.4", 62));

    CloneDetector clones;
    assert(clones.add("n/#c", "a@1", "a", "Buy cheap things now", 0, 3, 15).empty());
    assert(clones.add("n/#c", "a@1", "a", "buy  CHEAP things now", 1, 3, 15).empty()); // the same user again
    assert(clones.add("n/#other", "b@2", "b", "buy cheap things now", 1, 3, 15).empty());
    assert(clones.add("n/#c", "b@2", "b", "\x03" "04buy cheap things now", 2, 3, 15).empty());
    assert((clones.add("n/#c", "c@3", "c", "buy cheap things now", 3, 3, 15) == std::vector<std::string>{"a", "b", "c"}));
    assert((clones.add("n/#c", "d@4", "d", "buy cheap things now", 4, 3, 15) == std::vector<std::string>{"d"}));
    assert(clones.add("n/#c", "e@5", "e", "buy cheap things now", 40, 3, 15).empty()); // long after

    Strikes strikes;
    assert(strikes.add("x", 0, 60) == 1 && strikes.add("x", 10, 60) == 2 && strikes.add("y", 10, 60) == 1);
    assert(strikes.add("x", 100, 60) == 1);
    for (int i = 0; i < 200; i++) strikes.add("many" + std::to_string(i), 200, 60);
    assert(strikes.add("many199", 201, 60) == 2);
}

static void outbox() {
    assert(line_priority("PONG :x", true) == LinePriority::urgent && line_priority("NICK a", false) == LinePriority::urgent);
    assert(line_priority("NICK a", true) == LinePriority::action && line_priority("kick #c a", true) == LinePriority::action);
    assert(line_priority("PRIVMSG ChanServ :OP #c", true) == LinePriority::action && line_priority("PRIVMSG #c :hi", true) == LinePriority::talk);

    Outbox box; // one at once, then one a second
    assert(box.offer("PRIVMSG #c :1", LinePriority::talk, 0, 1, 1000) == Outbox::Offer::send_now);
    assert(box.offer("PRIVMSG #c :2", LinePriority::talk, 0, 1, 1000) == Outbox::Offer::queued);
    assert(box.offer("KICK #c a", LinePriority::action, 0, 1, 1000) == Outbox::Offer::queued);
    std::string line;
    assert(box.pending() && !box.next(line, 500, 1, 1000));
    assert(box.next(line, 1000, 1, 1000) && line == "KICK #c a");   // actions go first
    assert(box.next(line, 2000, 1, 1000) && line == "PRIVMSG #c :2" && !box.pending());
    box.offer("PRIVMSG #c :x", LinePriority::talk, 2000, 1, 1000);
    int queued = 0;
    while (box.offer(std::string(400, 'x'), LinePriority::talk, 2000, 1, 1000) == Outbox::Offer::queued) queued++;
    assert(queued > 5 && queued < 20); // a hard limit on what may wait
    box.clear();
    assert(!box.pending());

    LineQueue reports(32);
    reports.push_dropping_oldest("first report");
    reports.push_dropping_oldest("second report");
    reports.push_dropping_oldest("third report");
    assert(reports.pop(line) && line == "second report" && reports.pop(line) && line == "third report" && !reports.pop(line));
}

static void accounts() {
    AccountBook book;
    assert(book.note("net", "Alice", "a@h", "alice"));
    assert(!book.note("net", "alice", "A@H", "Alice")); // nothing new
    assert(book.find("net", "alice", "A@H") == "alice" && book.find("net", "alice", "x@h") == "" && book.find("other", "alice", "a@h") == "");
    assert(book.find("net", "alice", "") == "");
    book.note("net", "alice", "a@h", "alice2"); // replaced, not added
    assert(book.size() == 1 && book.find("net", "ALICE", "a@h") == "alice2");
    book.note("net", "bob", "b@h", "bob");
    book.rename("net", "alice", "bob"); // the previous holder of the nickname is gone
    assert(book.size() == 1 && book.find("net", "bob", "a@h") == "alice2" && book.find("net", "alice", "a@h") == "");
    book.rename("net", "bob", "BOB");
    assert(book.find("net", "bob", "a@h") == "alice2");
    book.note("net", "bob", "a@h", ""); // signed out
    assert(book.size() == 0);
    book.note("net", "long", "l@h", std::string(40, 'x')); // too long to keep: never matched by its beginning
    assert(book.size() == 0);
    for (size_t i = 0; i < AccountBook::CAPACITY + 10; i++) book.note("net", "n" + std::to_string(i), "u@h", "acc");
    assert(book.size() == AccountBook::CAPACITY && book.find("net", "n" + std::to_string(AccountBook::CAPACITY + 9), "u@h") == "acc");
    book.note("two", "z", "u@h", "z");
    book.forget_network("net");
    assert(book.size() == 1);
    book.forget("two", "z");
    assert(book.size() == 0);
}

static void access_lists() {
    // a nickname alone identifies nobody: a bare word is a services account, a mask must name a host
    assert(access_mask("*@h.example") == "*!*@h.example" && access_mask("alice") == "alice" && access_mask("a!b@c") == "a!b@c");
    for (const char* good : {"*!*@h.example", "al!*@*.isp.example", "*!*@2001:db8::1", "alice", "user:bob"}) assert(access_problem(good).empty());
    for (const char* bad : {"", "*!*@*", "alice!*@*", "*!alice@*", "*!*@*.*", "alice!ident", "a b", "a,b", "al*", "user:", "nick:x"}) assert(!access_problem(bad).empty());
    assert(!access_problem(std::string(32, 'a')).empty() && !access_problem("*!*@" + std::string(95, 'h')).empty());

    AccessList list;
    assert(list.add("net", "#a", 'o', "*!*@staff.example") && list.add("net", "#a", 'v', "carol") && list.add("net", "#a", 'h', "user:Bob"));
    assert(list.add("NET", "#A", 'v', "Carol") && list.all().size() == 3); // there already
    assert(!list.add("net", "#a", 'q', "x") && !list.add("net", "#a", 'o', "*!*@*") && !list.add("", "#a", 'o', "x") && !list.add("net", "", 'o', "x"));
    assert(!list.add("net", "#" + std::string(80, 'c'), 'o', "x")); // never cut short
    assert(list.any("net", "#A") && !list.any("net", "#b") && !list.any("other", "#a")); // one channel of one network
    assert(list.modes_for("net", "#a", "x!y@staff.example", "", "") == AUTO_OP);
    assert(list.modes_for("net", "#a", "carol!c@evil.example", "", "") == 0); // the nickname proves nothing
    assert(list.modes_for("net", "#a", "z!c@h", "CAROL", "") == AUTO_VOICE);
    assert(list.modes_for("net", "#a", "bob!b@h", "bob", "") == 0 && list.modes_for("net", "#a", "z!b@h", "", "bob") == AUTO_HALFOP);
    assert(list.modes_for("net", "#b", "x!y@staff.example", "carol", "bob") == 0 && list.modes_for("two", "#a", "x!y@staff.example", "carol", "bob") == 0);
    assert(list.modes_for("net", "#a", "x!y@staff.example", "carol", "bob") == (AUTO_OP | AUTO_HALFOP | AUTO_VOICE));
    assert((list.list("net", "#a", 'v') == std::vector<std::string>{"carol"}));
    assert(access_means("*!*@h", "a!b@h", "", "") && access_means("user:Bob", "a!b@h", "", "bob") && access_means("Carol", "a!b@h", "carol", ""));
    assert(!access_means("carol", "carol!c@h", "", "carol")); // neither a nickname nor an account of the bot is a services account
    assert(list.remove("net", "#a", 'v', "CAROL") && !list.remove("net", "#a", 'v', "carol") && !list.remove("net", "#a", 'o', "user:Bob"));
    for (size_t i = 0; i < AccessList::MAX + 5; i++) list.add("net", "#full", 'v', "n" + std::to_string(i));
    assert(list.all().size() == AccessList::MAX && !list.add("net", "#full", 'v', "more") && list.add("net", "#full", 'v', "n1"));
}

static void auto_modes() {
    assert(auto_bit('o') == AUTO_OP && auto_bit('q') == AUTO_OP && auto_bit('h') == AUTO_HALFOP && auto_bit('v') == AUTO_VOICE && !auto_bit('b'));
    assert((grant_lines({{'o', "a"}, {'v', "b"}, {'v', "c"}, {'h', "d"}}, 3) == std::vector<std::string>{"+ovv a b c", "+h d"}));
    assert(grant_lines({}, 3).empty() && grant_lines({{'v', "a"}}, 0) == std::vector<std::string>{"+v a"});
    const std::string who = "bob!~b@bad.example";
    assert(mask_restricts("*!*@bad.example", who, "") && mask_restricts("m:*!*@bad.example", who, ""));
    assert(mask_restricts("~q:bob!*@*", who, "") && mask_restricts("~t:5:*!*@bad.example", who, ""));
    assert(mask_restricts("$a:bobby", who, "Bobby") && mask_restricts("R:bobby", who, "bobby") && !mask_restricts("$a:bobby", who, ""));
    assert(!mask_restricts("*!*@good.example", who, "") && !mask_restricts("*!*@*", who, "") && !mask_restricts("bob", who, "bob") && !mask_restricts("$a", who, "a"));
    assert(mask_restricts("*!*@2001:db8::1", "a!b@2001:db8::1", ""));
    // the waiting time stands still: 40 s had passed when the pause began at 140, and still have after it
    assert(after_pause(100, 140, 500) == 460 && after_pause(140, 140, 500) == 500 && after_pause(300, 140, 500) == 500);
}

static void connect_commands() {
    assert(client_command("/mode -x", "Bot") == "MODE Bot -x" && client_command("  MODE +i-w ", "Bot") == "MODE Bot +i-w");
    assert(client_command("/umode -x", "Bot") == "MODE Bot -x" && client_command("/mode {nick} -x", "Bot") == "mode Bot -x");
    assert(client_command("/mode #c +m", "Bot") == "mode #c +m");
    assert(client_command("/msg NickServ IDENTIFY a pw", "Bot") == "PRIVMSG NickServ :IDENTIFY a pw");
    assert(client_command("notice #c :hi there", "Bot") == "NOTICE #c :hi there" && client_command("/msg x", "Bot").empty());
    assert(client_command("PRIVMSG #c :hi", "Bot") == "PRIVMSG #c :hi" && client_command("/quote OPER a b", "Bot") == "OPER a b");
    assert(client_command("/join #x key", "Bot") == "join #x key");
    assert(client_command("", "Bot").empty() && client_command(" / ", "Bot").empty() && client_command("/umode", "Bot").empty());
}

// A server restart seen from one channel: the numbers are the ones a guarded channel goes through
static void channel_limit() {
    const LimitRules rules{5, 30, 2, 300}; // margin, floor, slack, seconds before lowering
    FloatingLimit limit;
    assert(limit.next(0, rules, 0) == 0 && !limit.current);   // nobody counted yet: leave it alone
    assert(limit.next(22, rules, 0) == 30);                   // the floor
    assert(limit.next(25, rules, 30) == 0);                   // 25 + 5 still fits
    assert(limit.next(30, rules, 60) == 37);                  // a flood: raised one margin at a time
    assert(limit.next(22, rules, 90) == 0);                   // gone again: not lowered at once
    assert(limit.next(22, rules, 389) == 0);
    assert(limit.next(22, rules, 390) == 33);                 // then in steps
    assert(limit.next(22, rules, 420) == 30);
    assert(limit.next(22, rules, 450) == 0 && limit.current == 30);
    assert(limit.next(100, rules, 480) == 107);
    assert(limit.next(22, rules, 510) == 0);
    assert(limit.next(101, rules, 540) == 0);                 // busy again: the wait starts over
    assert(limit.next(22, rules, 570) == 0 && limit.next(22, rules, 840) == 0);
    int last = limit.current;
    for (int64_t at = 870; at < 1300; at += 30) {
        const int next = limit.next(22, rules, at);
        if (!next) continue;
        assert(last - next > rules.slack);                    // no MODE for a trifle
        last = next;
    }
    assert(limit.current == 31);                              // it rests within the slack of what is needed
}

static void releases() {
    assert(version_newer("0.2.0", "0.1.5") && version_newer("0.10.0", "0.9.9") && version_newer("1.0", "0.99.99"));
    assert(version_newer("0.2.0.1", "0.2.0"));
    assert(!version_newer("0.1.5", "0.1.5") && !version_newer("0.1.4", "0.1.5") && !version_newer("0.2", "0.2.0"));
    for (const char* bad : {"", "v0.3.0", "0.3.0-rc1", "0..3", ".3", "3.", "1.2.3.4.5", "9999999.0", " 9.0", "9.0 "}) {
        assert(!version_newer(bad, "0.1.5") && !version_newer("9.9.9", bad));
    }
    assert(release_file_name("polibot-0.2.0-update.bin") && release_file_name("a_b.bin"));
    for (const char* bad : {"", ".bin", "x.txt", "../x.bin", "a/b.bin", "a b.bin", "x.bin?y=1", ".hidden.bin", "http:x.bin", "a\\b.bin"}) {
        assert(!release_file_name(bad));
    }
    assert(!release_file_name(std::string(61, 'a') + ".bin") && release_file_name(std::string(60, 'a') + ".bin"));
    assert(sha256_text(std::string(64, 'a')) && sha256_text(std::string(64, '0')));
    assert(!sha256_text(std::string(63, 'a')) && !sha256_text(std::string(65, 'a')) && !sha256_text(std::string(64, 'g')) && !sha256_text(std::string(64, 'A')));
}

static void spam() {
    // what the bad word and caps filters look at
    assert(plain_text("b\x02" "ad\x03" "04,01word\x0f") == "badword");
    assert(plain_text("\x01" "ACTION waves\x01") == "waves\x01");
    assert(plain_text("ACTION stations") == "ACTION stations");
    auto advert = [](const char* line, bool channels = true, const char* allowed = "") { return find_advert(line, "#here", channels, allowed); };
    assert(advert("look at HTTP://Bad.Example/x now") == "bad.example" && advert("(https://a.example)") == "a.example");
    assert(advert("www.bad.example") == "www.bad.example" && advert("join discord.gg/abc123") == "discord.gg");
    assert(advert("\x03" "04,01ht\x02tp://hidden.example") == "hidden.example" && advert("http://user:pw@host.example:81/") == "host.example");
    assert(advert("come to #spam!") == "#spam" && advert("##elsewhere") == "##elsewhere");
    for (const char* fine : {"and/or", "3.5/10 stars", "e.g./i.e./x", "mail me@host.example", "me@host.example/x", "C# rocks",
                             "we are #1", "#HERE is nice", "file.txt and example.org", "ssh://host", "http://", "#", ""}) {
        assert(advert(fine).empty());
    }
    assert(advert("#other", false).empty() && advert("www.bad.example", false) == "www.bad.example");
    assert(advert("https://docs.good.example/a", true, "good.example, other.example").empty());
    assert(advert("https://evilgood.example", true, "good.example") == "evilgood.example");
    const auto names = name_words("@alice: Bob, carol... alice [dave]|x?");
    assert((names == std::vector<std::string>{"alice", "bob", "carol", "[dave]|x"}));
}

static void mode_locks() {
    assert(clean_mode_lock("+nt-s") == "+nt-s" && clean_mode_lock("nt") == "+nt" && clean_mode_lock("-s+t-t") == "-st");
    for (const char* bad : {"", "+k", "+l", "+o", "+b", "+m something", "+n!", "+"}) assert(clean_mode_lock(bad).empty());
    const ServerSupport support;
    assert(broken_modes("+nt-s", parse_modes(support, {"-t+s+i"}), "") == "+t-s");
    assert(broken_modes("+nt-s", parse_modes(support, {"+t-s"}), "").empty());
    assert(broken_modes("+t", parse_modes(support, {"-t+t"}), "").empty()); // the last word counts
    assert(broken_modes("-mi", parse_modes(support, {"+mi"}), "mi").empty()); // locked down
    assert(missing_modes("+nt-s", "ns", "") == "+t-s" && missing_modes("+nt-s", "nt", "").empty() && missing_modes("-m", "m", "m").empty());
}

static void crash_log() {
    static SavedLog log;
    std::memset(&log, 0xa5, sizeof(log)); // what memory holds after a power cut
    assert(!saved_log_line(log, 0));
    saved_log_add(log, 7, "first");
    saved_log_add(log, 8, "second");
    std::vector<std::string> read;
    auto collect = [&] {
        read.clear();
        for (size_t i = 0; i < SavedLog::LINES; i++) {
            if (const SavedLine* line = saved_log_line(log, i)) read.push_back(line->text);
        }
    };
    collect();
    assert((read == std::vector<std::string>{"first", "second"}));
    for (size_t i = 0; i < SavedLog::LINES; i++) saved_log_add(log, i, std::to_string(i).c_str());
    collect();
    assert(read.size() == SavedLog::LINES && read.front() == "0" && read.back() == std::to_string(SavedLog::LINES - 1));
    saved_log_add(log, 1, (std::string(146, 'x') + "\xc3\xa9").c_str()); // cut before the two-byte letter
    collect();
    assert(read.back() == std::string(146, 'x'));
    log.lines[(log.next + 1) % SavedLog::LINES].text[0] ^= 1; // damaged: left out
    collect();
    assert(read.size() == SavedLog::LINES - 1);
    log.next = 4000;
    collect();
    assert(read.empty());
}

static void mdns() {
    const uint8_t ip[4] = {192, 168, 1, 5};
    uint8_t out[192];
    auto query = [](const std::string& host, uint16_t type = 1, uint16_t klass = 1, uint16_t flags = 0) {
        std::vector<uint8_t> q = {0x12, 0x34, uint8_t(flags >> 8), uint8_t(flags), 0, 1, 0, 0, 0, 0, 0, 0};
        q.push_back(host.size());
        q.insert(q.end(), host.begin(), host.end());
        for (char b : std::string("\x05local\0", 7)) q.push_back(b);
        for (uint16_t v : {type, klass}) q.push_back(v >> 8), q.push_back(v & 0xff);
        return q;
    };
    auto ask = [&](const std::vector<uint8_t>& q, bool legacy = false, size_t room = sizeof(out)) {
        return mdns_reply(q.data(), q.size(), "polibot", ip, legacy, out, room);
    };
    MdnsReply r = ask(query("PoliBot"));
    // the address, and with it that there is no other kind
    assert(r.length == 12 + 29 + 43 && !r.unicast && out[0] == 0 && out[2] == 0x84 && out[5] == 0 && out[7] == 1 && out[11] == 1);
    assert(std::memcmp(out + 12 + 25, ip, 4) == 0 && out[12] == 7 && out[29] == 0x80);
    // asked for an IPv6 address: only an NSEC record (47) whose list holds A alone
    r = ask(query("polibot", 28));
    assert(r.length == 12 + 43 && out[7] == 1 && out[11] == 0 && out[28] == 47 && std::memcmp(out + r.length - 3, "\0\x01\x40", 3) == 0);
    assert(std::memcmp(out + 12, out + 12 + 25, 15) == 0);
    assert(ask(query("polibot", 255, 0x8001)).unicast);
    r = ask(query("polibot"), true);
    assert(r.length == 12 + 19 + 29 && r.unicast && out[0] == 0x12 && out[1] == 0x34 && out[5] == 1 && out[7] == 1 && out[11] == 0);
    r = ask(query("polibot", 28), true); // an ordinary resolver: its question back, and no answer
    assert(r.length == 12 + 19 && r.unicast && out[7] == 0 && out[28] == 28);
    assert(!ask(query("other")).length && !ask(query("polibo")).length && !ask(query("other", 28)).length);
    assert(!ask(query("polibot", 1, 1, 0x8400)).length && !ask(query("polibot"), false, 20).length);
    auto cut = query("polibot");
    for (size_t n = 0; n < cut.size(); n++) assert(!mdns_reply(cut.data(), n, "polibot", ip, false, out, sizeof(out)).length);
    // a second question whose name points back at the first one's "local"
    auto two = query("other");
    two[5] = 2;
    for (char b : std::string("\x07polibot\xc0\x12\0\x01\0\x01", 14)) two.push_back(b);
    assert(ask(two).length);
    // both kinds asked at once, the IPv6 one first: the address is what is answered
    auto both = query("polibot", 28);
    both[5] = 2;
    for (char b : std::string("\xc0\x0c\0\x01\0\x01", 6)) both.push_back(b);
    assert(ask(both).length == 12 + 29 + 43);
    // the longest name fits
    const std::string longest(32, 'a');
    const auto q = query(longest);
    assert(mdns_reply(q.data(), q.size(), longest, ip, false, out, sizeof(out)).length == 12 + 54 + 93);
    const std::vector<uint8_t> loop = {0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0xc0, 12, 0, 1, 0, 1}; // points at itself
    assert(!ask(loop).length);
    assert(valid_host_name("poli-bot2") && !valid_host_name("") && !valid_host_name("a.local") && !valid_host_name("-a") && !valid_host_name(std::string(33, 'a')));
}

static void proxies() {
    assert(valid_proxy_list("") && valid_proxy_list("10.0.0.1") && valid_proxy_list(" 10.0.0.1, 192.168.255.0 "));
    for (const char* bad : {"host.example", "10.0.0", "10.0.0.1.2", "256.0.0.1", "10..0.1", "0001.0.0.1", "::1", "10.0.0.1/24", "10.0.0.1;"}) {
        assert(!valid_proxy_list(bad));
    }
    assert(!valid_proxy_list("1.1.1.1 1.1.1.1 1.1.1.1 1.1.1.1 1.1.1.1 1.1.1.1 1.1.1.1 1.1.1.1 1.1.1.1"));
    assert(proxy_listed("10.0.0.1, 10.0.0.2", "10.0.0.2") && !proxy_listed("10.0.0.11", "10.0.0.1") && !proxy_listed("", "10.0.0.1") && !proxy_listed("10.0.0.1", ""));
    assert(forwarded_address("203.0.113.7") == "203.0.113.7" && forwarded_address("6.6.6.6, 203.0.113.7 ") == "203.0.113.7");
    assert(forwarded_address("2001:db8::1") == "2001:db8::1" && forwarded_address("::ffff:203.0.113.7") == "::ffff:203.0.113.7");
    for (const char* bad : {"", " ", "203.0.113.7,", "unknown", "203.0.113.7, <b>", "a:b", "1.2.3.4\r\nx"}) assert(forwarded_address(bad).empty());
}

static void exemptions_and_names() {
    AccessList list;
    assert(list.add("net", "#c", 'x', "alice") && list.add("net", "#c", 'v', "*!*@host.example"));
    assert(list.modes_for("net", "#c", "n!u@h", "alice", "") == AUTO_EXEMPT);
    assert(list.modes_for("net", "#c", "n!u@h", "", "") == 0 && list.modes_for("net", "#other", "n!u@h", "alice", "") == 0);
    assert(list.modes_for("net", "#c", "n!u@host.example", "alice", "") == (AUTO_EXEMPT | AUTO_VOICE));
    assert(!list.add("net", "#c", 'z', "alice") && list.remove("net", "#c", 'x', "ALICE"));

    assert(akick_by_name("account:x") && akick_by_name("RealName:x") && !akick_by_name("*!*@2001:db8::1"));
    for (const char* good : {"*!*@bad.example", "troll!*@*", "account:bo", "account:spam*", "realname:*viagra*", "realname:x"}) assert(akick_mask_ok(good));
    for (const char* bad : {"*!*@*", "account:", "account:*", "realname:*", "realname:*ab*", "realname:??????", "realname:two words"}) assert(!akick_mask_ok(bad));
    assert(akick_means("*!*@bad.example", "a!b@bad.example", "", "") && !akick_means("*!*@bad.example", "", "", ""));
    assert(akick_means("account:Spam*", "a!b@h", "spammer", "") && !akick_means("account:Spam*", "a!b@h", "", "spammer"));
    assert(akick_means("realname:*buy?now*", "", "", "please BUY now friend") && !akick_means("realname:*buy?now*", "a!b@h", "buy now", ""));
    // a real name or account is never read as a hostmask
    assert(!akick_means("account:bob", "account:bob", "", ""));

    ServerSupport support;
    support.apply({"MAXLIST=bqeI:100"});
    assert(support.ban_max == 100);
    support.apply({"MAXLIST=e:20,b:60"});
    assert(support.ban_max == 60);
}

static void hold_button() {
    HoldButton stuck;
    for (int64_t t = 0; t < 60000; t += 500) assert(!stuck.step(true, t, 10000)); // down since the start
    HoldButton b;
    assert(!b.step(false, 0, 10000) && !b.step(true, 500, 10000) && !b.step(true, 10000, 10000));
    assert(b.step(true, 10500, 10000));
    assert(!b.step(true, 11000, 10000) && !b.step(true, 40000, 10000)); // once per press
    assert(!b.step(false, 41000, 10000) && !b.step(true, 42000, 10000) && !b.step(true, 51000, 10000));
    assert(!b.step(false, 51500, 10000) && !b.step(true, 52000, 10000) && !b.step(true, 61900, 10000) && b.step(true, 62000, 10000));
}

static void notices() {
    NoticeBoard board;
    assert(board.add_reply("", "", "rules", "Be kind, {nick}") && board.add_reply("net", "#c", "rules", "Rules of {channel}"));
    assert(board.add_reply("other", "", "faq", "x"));
    assert(board.reply("net", "#C", "RULES") == "Rules of {channel}" && board.reply("net", "#d", "rules") == "Be kind, {nick}");
    assert(board.reply("net", "", "rules") == "Be kind, {nick}" && board.reply("net", "#c", "faq").empty());
    assert((board.names("net", "#c") == std::vector<std::string>{"rules"}));
    assert(fill_reply("{nick}: see {channel} {nick}", "al{nick}", "#c") == "al{nick}: see #c al{nick}");
    assert(!board.add_reply("", "", "two words", "x") && !board.add_reply("", "", "Rules", "x") && !board.add_reply("", "", "ok", "a\r\nQUIT"));
    assert(!board.add_reply("", "chan", "ok", "x") && !board.add_reply("", "", "ok", "") && !board.add_reply("", "", "ok", std::string(400, 'a')));
    for (size_t i = 0; i < MAX_REPLIES; i++) board.add_reply("", "", "n" + std::to_string(i), "x");
    assert(!board.add_reply("", "", "last", "x"));

    assert(board.add_announcement("", "#c", "hello", 5, true) && board.add_announcement("net", "#c", "net only", 60, false));
    assert(!board.add_announcement("", "", "x", 60, false) && !board.add_announcement("", "#c", "x", 4, false));
    assert(board.announcements("net", "#c").size() == 2 && board.announcements("far", "#c").size() == 1 && board.announcements("net", "#d").empty());
    const Announcement quiet = board.announcements("far", "#c")[0];
    AnnounceTimer timer{announcement_key(quiet), 300, 0};
    assert(!announce_now(timer, quiet, 299, 5));
    assert(announce_now(timer, quiet, 300, 5) && timer.due == 600);
    assert(!announce_now(timer, quiet, 600, 5) && timer.due == 900); // nobody has spoken since
    assert(announce_now(timer, quiet, 900, 6));
    Announcement loud = quiet;
    loud.only_if_active = false;
    assert(announce_now(timer, loud, 1200, 6));
    Announcement other = quiet;
    other.minutes = 6;
    assert(announcement_key(other) != announcement_key(quiet));
}

int main() {
    exemptions_and_names();
    hold_button();
    notices();
    proxies();
    spam();
    mode_locks();
    crash_log();
    mdns();
    releases();
    channel_limit();
    access_lists();
    auto_modes();
    connect_commands();
    accounts();
    masks();
    text();
    modes();
    members();
    limits();
    outbox();
    std::puts("logic: all checks passed");
}
