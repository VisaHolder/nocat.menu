// Kerosene - vehicle and ped model lists.
//
// Lists come from Kerosene\vehicles.txt and Kerosene\peds.txt ("category|name" or "category|name|0xKEY"),
// with a built-in copy as fallback. Each name becomes the game's 64-bit model key (util::modelKey).
// In game, every model is checked once (IS_MODEL_A_VEHICLE / IS_MODEL_A_PED with the full key, a few per
// frame); the menu hides models the game rejects, so the list on screen only holds models that exist in
// your game build. Checking starts only after a known-good model passes, so a check made while the game
// is still loading can't reject everything.
#include "kerosene.h"

#include <algorithm>

#include "models_default.inc"
// Those Kerosene's pull request #606 names: 34 by their model name, the rest only by their key (the game accepts each and makes a ped of it).
// name= is what the lists show, body= its body (wearlook::bodyOf). Left out: two gunmen of a mission nobody has named yet.
static const char* const kMorePeds[] = {
    "Police & Law|0xB647837703BBC0BB|0xB647837703BBC0BB|name=Highway Patrol (Female);body=f",
    "Police & Law|0xCA1803977EEBCB17|0xCA1803977EEBCB17|name=Highway Patrol (Male);body=m",
    "Police & Law|0xCD467D8B83531447|0xCD467D8B83531447|name=Motorcycle Cop (Female);body=f",
    "Police & Law|0xA91B05ECAD039F4C|0xA91B05ECAD039F4C|name=Motorcycle Cop (Male);body=m",
    "Police & Law|0xBB5F3E457C416D71|0xBB5F3E457C416D71|name=Police Officer (Female);body=f",
    "Police & Law|0x68D3B7254CB437F4|0x68D3B7254CB437F4|name=Police Officer (Male);body=m",
    "Police & Law|0xE730D450677EF07D|0xE730D450677EF07D|name=Sheriff's Deputy (Female);body=f",
    "Security & Guards|s_f_x_nm_decordistrictsecurity_00||name=Decor District Security (Female);body=f",
    "Security & Guards|s_f_x_po_portvcsecurity_00||name=Port Security (Female);body=f",
    "Security & Guards|s_m_x_nm_decordistrictsecurity_00||name=Decor District Security (Male);body=m",
    "Security & Guards|s_m_x_nm_jackofheartsbouncer_00||name=Jack of Hearts Bouncer (Male);body=m",
    "Security & Guards|s_m_x_po_portvcsecurity_00||name=Port Security (Male);body=m",
    "Security & Guards|0x75EF9A814C79D11E|0x75EF9A814C79D11E|name=Security Guard (Female);body=f",
    "Security & Guards|0xF2D6C3571C4EE536|0xF2D6C3571C4EE536|name=Security Guard (Female) 2;body=f",
    "Security & Guards|0xDA1F7247F5886A15|0xDA1F7247F5886A15|name=Security Guard (Female) 3;body=f",
    "Security & Guards|0x8DC8FBBF9179A8A6|0x8DC8FBBF9179A8A6|name=Security Guard (Male);body=m",
    "Security & Guards|0x74D8AB49634C721F|0x74D8AB49634C721F|name=Security Guard (Male) 2;body=m",
    "Security & Guards|0x12244710D6953897|0x12244710D6953897|name=Security Guard (Male) 3;body=m",
    "Fire & Medical|0x96DC09D41288C75C|0x96DC09D41288C75C|name=Lifeguard (Female);body=f",
    "Fire & Medical|0x12DD8262BBAD9DF9|0x12DD8262BBAD9DF9|name=Lifeguard (Male);body=m",
    "Gangs|0xB2A113B6CB2E9761|0xB2A113B6CB2E9761|name=PTT Youngin$ (Female);body=f",
    "Gangs|0x5529C79EA27CF837|0x5529C79EA27CF837|name=PTT Youngin$ (Female) 2;body=f",
    "Gangs|0x197266AB6312A9B4|0x197266AB6312A9B4|name=PTT Youngin$ (Male);body=m",
    "Gangs|0x7BF0A84891A9A1CD|0x7BF0A84891A9A1CD|name=PTT Youngin$ (Male) 2;body=m",
    "Gangs|0x304BA43AF11FFCD4|0x304BA43AF11FFCD4|name=PTT Youngin$ (Male) 3;body=m",
    "Gangs|0xCD6D751BA0862BF7|0xCD6D751BA0862BF7|name=PTT Youngin$ (Male) 4;body=m",
    "Gangs|0x5CBCBE1A1C369F0A|0x5CBCBE1A1C369F0A|name=Polilla Negra (Male);body=m",
    "Criminals & Prisoners|0x0F9F20C953DB4444|0x0F9F20C953DB4444|name=Criminal (Male);body=m",
    "Ambient Male|a_m_x_ob_touristgay_mixed_mixed_mid_00||name=Ocean Beach Tourist (Male);body=m",
    "Ambient Male|0x30C3362D81CF7391|0x30C3362D81CF7391|name=Hipster (Male);body=m",
    "Ambient Male|0x62323A6816D4DBC0|0x62323A6816D4DBC0|name=Tourist (Male);body=m",
    "Ambient Male|0x4C3BD10DFFF60FA7|0x4C3BD10DFFF60FA7|name=Tourist (Male) 2;body=m",
    "Ambient Male|0x17C4637645176C69|0x17C4637645176C69|name=Unnamed (Male);body=m",
    "Ambient Male|0x6B84F96F9EA20EAB|0x6B84F96F9EA20EAB|name=Unnamed (Male) 2;body=m",
    "Ambient Male|0xE51238AD71B86CAC|0xE51238AD71B86CAC|name=Unnamed (Male) 3;body=m",
    "Ambient Male|0xF77B6CC7A5031C40|0xF77B6CC7A5031C40|name=Unnamed (Male) 4;body=m",
    "Ambient Male|0x2AA8005A9FD80624|0x2AA8005A9FD80624|name=Unnamed (Male) 5;body=m",
    "Ambient Male|0x1F17FBDC7D53DFC8|0x1F17FBDC7D53DFC8|name=Unnamed (Male) 6;body=m",
    "Ambient Male|0xC1B25CC39E4D8A3A|0xC1B25CC39E4D8A3A|name=Unnamed (Male) 7;body=m",
    "Ambient Male|0x512A51F5FD0D837C|0x512A51F5FD0D837C|name=Unnamed (Male) 8;body=m",
    "Ambient Male|0xA4DCCF8FCC94622E|0xA4DCCF8FCC94622E|name=Unnamed (Male) 9;body=m",
    "Ambient Male|0xCCFE2FB51D21CD7F|0xCCFE2FB51D21CD7F|name=Unnamed (Male) 10;body=m",
    "Ambient Male|0x7AADCA0701E01E3C|0x7AADCA0701E01E3C|name=Unnamed (Male) 11;body=m",
    "Ambient Male|0xDC10E5BE052CBBA1|0xDC10E5BE052CBBA1|name=Unnamed (Male) 12;body=m",
    "Ambient Male|0x72A25918857F0EC1|0x72A25918857F0EC1|name=Unnamed (Male) 13;body=m",
    "Ambient Male|0x28DC466579C3A44E|0x28DC466579C3A44E|name=Unnamed (Male) 14;body=m",
    "Ambient Male|0x5FA4DA0613EC4B94|0x5FA4DA0613EC4B94|name=Unnamed (Male) 15;body=m",
    "Ambient Male|0xDE58FA9F7B94800E|0xDE58FA9F7B94800E|name=Unnamed (Male) 16;body=m",
    "Ambient Male|0xFB4B89944DD4F2D6|0xFB4B89944DD4F2D6|name=Unnamed (Male) 17;body=m",
    "Ambient Male|0x54351B947580FCB9|0x54351B947580FCB9|name=Unnamed (Male) 18;body=m",
    "Ambient Male|0x2DFF8E87894545CC|0x2DFF8E87894545CC|name=Unnamed (Male) 19;body=m",
    "Ambient Male|0xFDCE7CCE1C8C6A1B|0xFDCE7CCE1C8C6A1B|name=Unnamed (Male) 20;body=m",
    "Ambient Male|0x6EF996D886DE09A8|0x6EF996D886DE09A8|name=Unnamed (Male) 21;body=m",
    "Ambient Male|0xA95F49887C25AA66|0xA95F49887C25AA66|name=Unnamed (Male) 22;body=m",
    "Ambient Male|0xB19D9D2801C05A92|0xB19D9D2801C05A92|name=Unnamed (Male) 23;body=m",
    "Ambient Male|0xCB7782B68C490D14|0xCB7782B68C490D14|name=Unnamed (Male) 24;body=m",
    "Ambient Male|0x6CA5AB64F6076F95|0x6CA5AB64F6076F95|name=Unnamed (Male) 25;body=m",
    "Ambient Male|0x5936B1C2987D92D9|0x5936B1C2987D92D9|name=Unnamed (Male) 26;body=m",
    "Ambient Male|0x6DE3FCE7BB060BFD|0x6DE3FCE7BB060BFD|name=Unnamed (Male) 27;body=m",
    "Ambient Male|0x396657C76EE9A2D0|0x396657C76EE9A2D0|name=Unnamed (Male) 28;body=m",
    "Ambient Male|0xA4F1D4B3B250701C|0xA4F1D4B3B250701C|name=Unnamed (Male) 29;body=m",
    "Ambient Male|0xF22AF9C505B6FAF4|0xF22AF9C505B6FAF4|name=Unnamed (Male) 30;body=m",
    "Ambient Male|0x24AFD71A81BA5182|0x24AFD71A81BA5182|name=Unnamed (Male) 31;body=m",
    "Ambient Male|0x4B8192A746D86C26|0x4B8192A746D86C26|name=Unnamed (Male) 32;body=m",
    "Ambient Female|a_f_x_aa_genpopfashionista_mixed_mixed_high_00||name=Fashionista (Female);body=f",
    "Ambient Female|0x1802764F4C7FF49D|0x1802764F4C7FF49D|name=Hipster (Female);body=f",
    "Ambient Female|0x592AFFD763C04BE0|0x592AFFD763C04BE0|name=Tourist (Female);body=f",
    "Ambient Female|0x52ABBC864B89FD88|0x52ABBC864B89FD88|name=Unnamed (Female);body=f",
    "Ambient Female|0x811CE08F26A79F33|0x811CE08F26A79F33|name=Unnamed (Female) 2;body=f",
    "Ambient Female|0x31020195D1E12244|0x31020195D1E12244|name=Unnamed (Female) 3;body=f",
    "Ambient Female|0xC23397A555C7F2C3|0xC23397A555C7F2C3|name=Unnamed (Female) 4;body=f",
    "Ambient Female|0x30847711CF65FEC7|0x30847711CF65FEC7|name=Unnamed (Female) 5;body=f",
    "Ambient Female|0x0D709010C326EC67|0x0D709010C326EC67|name=Unnamed (Female) 6;body=f",
    "Ambient Female|0x9E2CEFF779E0A57C|0x9E2CEFF779E0A57C|name=Unnamed (Female) 7;body=f",
    "Ambient Female|0x07DB036D63FCD09C|0x07DB036D63FCD09C|name=Unnamed (Female) 8;body=f",
    "Ambient Female|0xB86BC3C1DF91E198|0xB86BC3C1DF91E198|name=Unnamed (Female) 9;body=f",
    "Ambient Female|0xF19245E02FB5D354|0xF19245E02FB5D354|name=Unnamed (Female) 10;body=f",
    "Ambient Female|0xD1C18088FFBC3A1C|0xD1C18088FFBC3A1C|name=Unnamed (Female) 11;body=f",
    "Ambient Female|0x1B20EE80F3710429|0x1B20EE80F3710429|name=Unnamed (Female) 12;body=f",
    "Ambient Female|0xC87C54F782C6A161|0xC87C54F782C6A161|name=Unnamed (Female) 13;body=f",
    "Ambient Female|0x095E87D1FB5EA471|0x095E87D1FB5EA471|name=Unnamed (Female) 14;body=f",
    "Ambient Female|0x3AEF4A8A54900771|0x3AEF4A8A54900771|name=Unnamed (Female) 15;body=f",
    "Ambient Female|0x6547FFFFE1FE8818|0x6547FFFFE1FE8818|name=Unnamed (Female) 16;body=f",
    "Ambient Female|0xAAA28BDB00FFFD18|0xAAA28BDB00FFFD18|name=Unnamed (Female) 17;body=f",
    "Ambient Female|0xC1DB019E8DA8B10E|0xC1DB019E8DA8B10E|name=Unnamed (Female) 18;body=f",
    "Ambient Female|0x913977D9FA7B59D3|0x913977D9FA7B59D3|name=Unnamed (Female) 19;body=f",
    "Ambient Female|0x2584CDBC23C4B4E1|0x2584CDBC23C4B4E1|name=Unnamed (Female) 20;body=f",
    "Ambient Female|0x9A4A633A0C2327F8|0x9A4A633A0C2327F8|name=Unnamed (Female) 21;body=f",
    "Ambient Female|0x3A9C1902F8268B09|0x3A9C1902F8268B09|name=Unnamed (Female) 22;body=f",
    "Ambient Female|0xDE7DF45417FEC2F3|0xDE7DF45417FEC2F3|name=Unnamed (Female) 23;body=f",
    "Ambient Female|0x247F54E7AF304821|0x247F54E7AF304821|name=Unnamed (Female) 24;body=f",
    "Ambient Female|0x1E42A1B41FA556A9|0x1E42A1B41FA556A9|name=Unnamed (Female) 25;body=f",
    "Ambient Female|0x0F9F91E774BB9043|0x0F9F91E774BB9043|name=Unnamed (Female) 26;body=f",
    "Beach & Water|0x6575D2CCA5469A07|0x6575D2CCA5469A07|name=Beach (Female);body=f",
    "Beach & Water|0x0BAEF35F9DCB23CB|0x0BAEF35F9DCB23CB|name=Beach (Female) 2;body=f",
    "Beach & Water|0xDABB223FDAC8A2DC|0xDABB223FDAC8A2DC|name=Beach (Female) 3;body=f",
    "Beach & Water|0xF826778F2FB1F553|0xF826778F2FB1F553|name=Beach (Female) 4;body=f",
    "Beach & Water|0x13C00A129419ACF3|0x13C00A129419ACF3|name=Beach (Female) 5;body=f",
    "Beach & Water|0x6A1D30F0096587C4|0x6A1D30F0096587C4|name=Beach (Female) 6;body=f",
    "Beach & Water|0x1BF22DC343350121|0x1BF22DC343350121|name=Beach (Female) 7;body=f",
    "Beach & Water|0xBBE437DC1DEF0367|0xBBE437DC1DEF0367|name=Beach (Female) 8;body=f",
    "Beach & Water|0x5BD7E1B0A2CEE580|0x5BD7E1B0A2CEE580|name=Beach (Female) 9;body=f",
    "Beach & Water|0xE03E20A748584F9C|0xE03E20A748584F9C|name=Beach (Female) 10;body=f",
    "Beach & Water|0x6B2EB8E54B9662D1|0x6B2EB8E54B9662D1|name=Beach (Female) 11;body=f",
    "Beach & Water|0x90EB642C517C9839|0x90EB642C517C9839|name=Beach (Female) 12;body=f",
    "Beach & Water|0x591A34323859B3D8|0x591A34323859B3D8|name=Beach (Male);body=m",
    "Beach & Water|0xFB1E7D490FB5EB34|0xFB1E7D490FB5EB34|name=Beach (Male) 2;body=m",
    "Beach & Water|0x9225E8C47D8B20FF|0x9225E8C47D8B20FF|name=Beach (Male) 3;body=m",
    "Beach & Water|0xC0FE31ACB8462601|0xC0FE31ACB8462601|name=Beach (Male) 4;body=m",
    "Beach & Water|0xBDA5B94511BCC18B|0xBDA5B94511BCC18B|name=Beach (Male) 5;body=m",
    "Beach & Water|0xDC21AA08E7433D5D|0xDC21AA08E7433D5D|name=Beach (Male) 6;body=m",
    "Beach & Water|0x07C05FB89745CB04|0x07C05FB89745CB04|name=Beach (Male) 7;body=m",
    "Beach & Water|0x19AB005266E2842C|0x19AB005266E2842C|name=Beach (Male) 8;body=m",
    "Beach & Water|0x13E8DCBC2A53D690|0x13E8DCBC2A53D690|name=Beach (Male) 9;body=m",
    "Beach & Water|0xB16F5B07F9FDF326|0xB16F5B07F9FDF326|name=Beach (Male) 10;body=m",
    "Beach & Water|0xDFF13643C9357A31|0xDFF13643C9357A31|name=Nudist (Male);body=m",
    "Beach & Water|0xF418AB4562F9A89B|0xF418AB4562F9A89B|name=Wetsuit (Female);body=f",
    "Beach & Water|0xFEBBC24BD1B76E05|0xFEBBC24BD1B76E05|name=Wetsuit (Male);body=m",
    "Sports & Fitness|0x9849708444BD7373|0x9849708444BD7373|name=Activewear (Female);body=f",
    "Sports & Fitness|0x3813024236A7DF99|0x3813024236A7DF99|name=Activewear (Female) 2;body=f",
    "Sports & Fitness|0x4693EC1A4F1DEA29|0x4693EC1A4F1DEA29|name=Activewear (Female) 3;body=f",
    "Sports & Fitness|0x542F18B85D3D83EE|0x542F18B85D3D83EE|name=Activewear (Male);body=m",
    "Sports & Fitness|0x69B56D437048D97F|0x69B56D437048D97F|name=Biker (Male);body=m",
    "Sports & Fitness|0x444A3C58AD0F621E|0x444A3C58AD0F621E|name=Bodybuilder (Male);body=b",
    "Sports & Fitness|0x781360111F14C414|0x781360111F14C414|name=Bodybuilder (Male) 2;body=b",
    "Sports & Fitness|0x0383108D1B993F92|0x0383108D1B993F92|name=Cyclist (Male);body=m",
    "Sports & Fitness|0xDF99ED597CAB16B6|0xDF99ED597CAB16B6|name=Motocross Rider (Female);body=f",
    "Sports & Fitness|0xC848E61CAF8384CA|0xC848E61CAF8384CA|name=Motocross Rider (Male);body=m",
    "Sports & Fitness|0x73DF05A56D04B93C|0x73DF05A56D04B93C|name=Motorcyclist (Male);body=m",
    "Sports & Fitness|0xFA3AE619E4EEBE07|0xFA3AE619E4EEBE07|name=Motorcyclist (Male) 2;body=m",
    "Sports & Fitness|0xE45ED61B2867C160|0xE45ED61B2867C160|name=Race Driver (Female);body=f",
    "Sports & Fitness|0xB690372A3E5EF3DB|0xB690372A3E5EF3DB|name=Race Driver (Male);body=m",
    "Nightlife & Entertainment|s_f_x_nm_bartenderjackofhearts_00||name=Jack of Hearts Bartender (Female);body=f",
    "Nightlife & Entertainment|s_f_x_nm_bottleservicejackofhearts_00||name=Jack of Hearts Bottle Service (Female);body=f",
    "Nightlife & Entertainment|s_f_x_nm_dancerjackofhearts_00||name=Jack of Hearts Dancer (Female);body=f",
    "Nightlife & Entertainment|s_m_x_nm_jackofheartsdj_00||name=Jack of Hearts DJ (Male);body=m",
    "Nightlife & Entertainment|0x5D4C75E3A4F64366|0x5D4C75E3A4F64366|name=Dancer (Female);body=f",
    "Nightlife & Entertainment|0x0E4C42D9FF565BC2|0x0E4C42D9FF565BC2|name=Dancer (Female) 2;body=f",
    "Nightlife & Entertainment|0x5820C6C50F43E5B5|0x5820C6C50F43E5B5|name=Dancer (Female) 3;body=f",
    "Nightlife & Entertainment|0x08B175EF516DB719|0x08B175EF516DB719|name=Dancer (Female) 4;body=f",
    "Nightlife & Entertainment|0x8A393AF22E1D105E|0x8A393AF22E1D105E|name=Dancer (Female) 5;body=f",
    "Nightlife & Entertainment|0x26C0D32696AB3802|0x26C0D32696AB3802|name=Dancer (Female) 6;body=f",
    "Nightlife & Entertainment|0xC1F0717847F9BD35|0xC1F0717847F9BD35|name=Nightlife (Female);body=f",
    "Service & Workers|s_f_x_aa_attractionsstaffswampsafari_00||name=Swamp Safari Staff (Female);body=f",
    "Service & Workers|s_m_x_aa_attractionsstaffswampsafari_00||name=Swamp Safari Staff (Male);body=m",
    "Service & Workers|s_m_x_aa_golfcoursegroundskeeper_00||name=Golf Groundskeeper (Male);body=m",
    "Service & Workers|s_m_x_kl_marinaattendantbriansmarina_00||name=Brian's Marina Attendant (Male);body=m",
    "Service & Workers|0x2553FD2B8985E051|0x2553FD2B8985E051|name=Lab Coat (Female);body=f",
    "Service & Workers|0xC9DAA51EBDF50D3F|0xC9DAA51EBDF50D3F|name=Oceanarium Staff (Female);body=f",
    "Service & Workers|0x337EDBB153B5AE18|0x337EDBB153B5AE18|name=Oceanarium Staff (Male);body=m",
    "Service & Workers|0x153D0F06B005F462|0x153D0F06B005F462|name=Staff (Female);body=f",
    "Service & Workers|0xCDFE5C7F94E55F7B|0xCDFE5C7F94E55F7B|name=Staff (Female) 2;body=f",
    "Service & Workers|0x72B8E82DDE67CBC9|0x72B8E82DDE67CBC9|name=Staff (Female) 3;body=f",
    "Service & Workers|0x6CD674CBCF7160AE|0x6CD674CBCF7160AE|name=Staff (Female) 4;body=f",
    "Service & Workers|0x96E6F7B19E096795|0x96E6F7B19E096795|name=Staff (Female) 5;body=f",
    "Service & Workers|0x17E1D072B9D0E29C|0x17E1D072B9D0E29C|name=Staff (Female) 6;body=f",
    "Service & Workers|0x937066308B5C569E|0x937066308B5C569E|name=Staff (Female) 7;body=f",
    "Service & Workers|0x7EB9CC038FAD69E7|0x7EB9CC038FAD69E7|name=Staff (Female) 8;body=f",
    "Service & Workers|0x1C07D48BD06A2DE2|0x1C07D48BD06A2DE2|name=Staff (Female) 9;body=f",
    "Service & Workers|0x25EC323C18A1D23A|0x25EC323C18A1D23A|name=Staff (Female) 10;body=f",
    "Service & Workers|0xB9FB8EE114EF8ED7|0xB9FB8EE114EF8ED7|name=Staff (Male);body=m",
    "Service & Workers|0x1874FB3AA79FFB67|0x1874FB3AA79FFB67|name=Staff (Male) 2;body=m",
    "Service & Workers|0x27B9B978A2F2170D|0x27B9B978A2F2170D|name=Staff (Male) 3;body=m",
    "Service & Workers|0x6BEE018B655AFC64|0x6BEE018B655AFC64|name=Staff (Male) 4;body=m",
    "Service & Workers|0x10EBA7C28C29F00F|0x10EBA7C28C29F00F|name=Staff (Male) 5;body=m",
    "Service & Workers|0x8B64B53E87A35D3B|0x8B64B53E87A35D3B|name=Staff (Male) 6;body=m",
    "Service & Workers|0x595D63438780DDFD|0x595D63438780DDFD|name=Staff (Male) 7;body=m",
    "Service & Workers|0xB80FBC661415EAD2|0xB80FBC661415EAD2|name=Staff (Male) 8;body=m",
    "Service & Workers|0xE66209DB0C9C4A0A|0xE66209DB0C9C4A0A|name=Staff (Male) 9;body=m",
    "Service & Workers|0xB829B6F94CBEB681|0xB829B6F94CBEB681|name=Staff (Male) 10;body=m",
    "Service & Workers|0xEA44AB7489478542|0xEA44AB7489478542|name=Staff (Male) 11;body=m",
    "Service & Workers|0x0EEF5BEE569A6B81|0x0EEF5BEE569A6B81|name=Staff (Male) 12;body=m",
    "Service & Workers|0x242CFB80B867CFD5|0x242CFB80B867CFD5|name=Staff (Male) 13;body=m",
    "Service & Workers|0x00877B07824E6D74|0x00877B07824E6D74|name=Staff (Male) 14;body=m",
    "Service & Workers|0x33094F9B1C1DC640|0x33094F9B1C1DC640|name=Staff (Male) 15;body=m",
    "Service & Workers|0x82F99EF332D1A7CF|0x82F99EF332D1A7CF|name=Staff (Male) 16;body=m",
    "Shops & Retail|s_f_x_nm_shopkeeperclothinglittlecuba_00||name=Little Cuba Clothes Shop (Female);body=f",
    "Shops & Retail|s_m_x_nm_shopkeeperclothinglittlecuba_00||name=Little Cuba Clothes Shop (Male);body=m",
    "Shops & Retail|0x3E1500D1253A2474|0x3E1500D1253A2474|name=Shopkeeper (Female);body=f",
    "Shops & Retail|0xBADF481359D393AF|0xBADF481359D393AF|name=Shopkeeper (Female) 2;body=f",
    "Shops & Retail|0x591535639CA309A9|0x591535639CA309A9|name=Shopkeeper (Male);body=m",
    "Shops & Retail|0x508A93225237FF17|0x508A93225237FF17|name=Shopkeeper (Male) 2;body=m",
    "Shops & Retail|0x63DF0B46600A8CED|0x63DF0B46600A8CED|name=Shopkeeper (Male) 3;body=m",
    "Food & Drink|s_f_x_ns_restaurantstafflaperle_00||name=La Perle Staff (Female);body=f",
    "Food & Drink|s_f_x_ob_restaurantstaffoceanviewhotel_00||name=Ocean View Hotel Staff (Female);body=f",
    "Food & Drink|s_m_x_ns_restaurantstafflaperle_00||name=La Perle Staff (Male);body=m",
    "Food & Drink|0x1DC2C1DA4D4438AA|0x1DC2C1DA4D4438AA|name=Bar Staff (Male);body=m",
    "Food & Drink|0x121475E2F06F8F15|0x121475E2F06F8F15|name=Bar Staff (Male) 2;body=m",
    "Food & Drink|0x9BB7FC355641D68F|0x9BB7FC355641D68F|name=Kitchen Staff (Female);body=f",
    "Food & Drink|0x1B235B7E8EB56DBF|0x1B235B7E8EB56DBF|name=Kitchen Staff (Male);body=m",
    "Food & Drink|0x295AFF49CD6DC17B|0x295AFF49CD6DC17B|name=Waiting Staff (Female);body=f",
    "Food & Drink|0x403A39200300F15E|0x403A39200300F15E|name=Waiting Staff (Female) 2;body=f",
    "Food & Drink|0x3A7801F58FF68CD9|0x3A7801F58FF68CD9|name=Waiting Staff (Male);body=m",
    "Tattoo & Salons|s_f_x_ab_carolinestarlingbarber_00||name=Caroline Starling Barber (Female);body=f",
    "Tattoo & Salons|s_f_x_bv_abetteryousalon_00||name=A Better You Salon (Female);body=f",
    "Tattoo & Salons|s_f_x_ca_hairbyclair_00||name=Hair by Clair (Female);body=f",
    "Tattoo & Salons|s_f_x_ns_fabiolassalon_00||name=Fabiola's Salon (Female);body=f",
    "Tattoo & Salons|s_f_x_pb_aucourant_00||name=Au Courant Salon (Female);body=f",
    "Tattoo & Salons|s_f_x_wb_loriscotthairbeauty_00||name=Lori Scott Hair & Beauty (Female);body=f",
    "Tattoo & Salons|s_m_x_ab_carolinestarlingbarber_00||name=Caroline Starling Barber (Male);body=m",
    "Tattoo & Salons|s_m_x_bv_abetteryousalon_00||name=A Better You Salon (Male);body=m",
    "Tattoo & Salons|s_m_x_ca_hairbyclair_00||name=Hair by Clair (Male);body=m",
    "Tattoo & Salons|s_m_x_ns_fabiolassalon_00||name=Fabiola's Salon (Male);body=m",
    "Tattoo & Salons|s_m_x_pb_aucourant_00||name=Au Courant Salon (Male);body=m",
    "Tattoo & Salons|s_m_x_wb_loriscotthairbeauty_00||name=Lori Scott Hair & Beauty (Male);body=m",
    "Trades & Labor|s_m_x_di_daltonislandlandscapers_00||name=Dalton Island Landscaper (Male);body=m",
    "Trades & Labor|s_m_x_nm_decordistrictsanitation_00||name=Decor District Sanitation (Male);body=m",
    "Trades & Labor|0x4174B6F129797931|0x4174B6F129797931|name=Worker (Female);body=f",
    "Trades & Labor|0x09437E9FC13F503F|0x09437E9FC13F503F|name=Worker (Female) 2;body=f",
    "Trades & Labor|0xC5578E58E49519D9|0xC5578E58E49519D9|name=Worker (Female) 3;body=f",
    "Trades & Labor|0x60B8CC0D9F7CB0D2|0x60B8CC0D9F7CB0D2|name=Worker (Male);body=m",
    "Trades & Labor|0xF15F6728386C4FBC|0xF15F6728386C4FBC|name=Worker (Male) 2;body=m",
    "Trades & Labor|0x6DCEA1AF681CD7AD|0x6DCEA1AF681CD7AD|name=Worker (Male) 3;body=m",
    "Trades & Labor|0x918DD687F669AA32|0x918DD687F669AA32|name=Worker (Male) 4;body=m",
    "Drivers & Transport|0xF6103D0D53EA7229|0xF6103D0D53EA7229|name=Helicopter Crew (Male);body=m",
};

namespace models {
namespace {
std::vector<Model> g_list[2];
std::vector<Category> g_cats[2];
size_t g_next[2] = {0, 0};
int g_checked[2] = {0, 0}, g_accepted[2] = {0, 0};
bool g_calibrated[2] = {false, false};
constexpr uint64_t kKnownVehicle = 0x4A107770FE63D53Aull;  // "buffalo", from the game's model table
constexpr uint64_t kKnownPed = 0x6B13B6B43F959856ull;      // "player_story000_00", the protagonist

int categoryIndex(Kind k, const std::string& name) {
    auto& cats = g_cats[k];
    for (size_t i = 0; i < cats.size(); ++i)
        if (cats[i].name == name) return int(i);
    cats.push_back({name, {}});
    return int(cats.size() - 1);
}

void addLine(Kind k, const std::string& raw) {
    std::string l = util::trim(raw);
    if (l.empty() || l[0] == '#') return;
    std::vector<std::string> parts = util::split(l, '|');
    Model m;
    if (parts.size() == 1) {
        m.category = "Other";
        m.name = util::trim(parts[0]);
    } else {
        m.category = util::trim(parts[0]);
        m.name = util::trim(parts[1]);
    }
    if (m.name.empty()) return;
    if (parts.size() >= 3 && parts[2].size() > 2) m.key = strtoull(util::trim(parts[2]).c_str(), nullptr, 16);
    if (!m.key) m.key = util::modelKey(m.name);
    if (parts.size() >= 4) {
        // "title=" (0.11.1) is the game's English name, not a version: it's taken out, so a plain row stays plain.
        std::string setup;
        for (const std::string& kv : util::split(util::trim(parts[3]), ';')) {
            const std::string t = util::trim(kv);
            if (t.rfind("title=", 0) == 0) m.title = util::trim(t.substr(6));
            else if (!t.empty()) setup += (setup.empty() ? "" : ";") + t;
        }
        m.setup = setup;
    }
    // A model may be listed under several categories (polmav: Helicopters and Emergency), and captured several times
    // in different versions (a police and a plain Lowline).
    for (const Model& o : g_list[k])
        if (o.key == m.key && o.category == m.category && o.setup == m.setup) return;
    g_list[k].push_back(m);
    g_cats[k][size_t(categoryIndex(k, m.category))].items.push_back(int(g_list[k].size() - 1));
}

template <size_t N>
void loadKind(Kind k, const wchar_t* file, const char* const (&fallback)[N]) {
    g_list[k].clear();
    g_cats[k].clear();
    std::wstring path = util::dataDir() + file;
    std::vector<std::string> lines = util::readLines(path);
    if (k == PEDS && !lines.empty()) {
        // A peds.txt from before 0.10.0 has its 94 animals under one "Animals" heading, and an update that keeps the
        // old data folder (copying only Kerosene.asi) would hide the 310 by class and habitat. When the file has no
        // "Animals/<Class>/<Habitat>" line, its old Animals lines give way to the built-in ones.
        auto starts = [](const std::string& l, const char* p) { return util::trim(l).rfind(p, 0) == 0; };
        if (std::none_of(lines.begin(), lines.end(), [&](const std::string& l) { return starts(l, "Animals/"); })) {
            size_t old = lines.size();
            lines.erase(std::remove_if(lines.begin(), lines.end(), [&](const std::string& l) { return starts(l, "Animals|"); }),
                        lines.end());
            size_t added = 0;
            for (const char* l : fallback)
                if (starts(l, "Animals/")) lines.push_back(l), ++added;
            util::log("%s is from before 0.10.0: its %zu animals replaced by the built-in %zu (copy the new peds.txt to keep this quiet)",
                      util::toUtf8(path).c_str(), old - (lines.size() - added), added);
        }
    }
    if (!lines.empty()) {
        for (const std::string& l : lines) addLine(k, l);
        util::log("%s: %zu models in %zu categories", util::toUtf8(path).c_str(), g_list[k].size(), g_cats[k].size());
    }
    if (k == VEHICLES) {  // Add Current Vehicle to List writes here (0.9.2), so a new vehicles.txt never loses them
        const std::vector<std::string> mine = util::readLines(util::dataDir() + L"vehicles_captured.txt");
        for (const std::string& l : mine) addLine(k, l);
        if (!mine.empty()) util::log("vehicles_captured.txt: %zu lines", mine.size());
    }
    if (g_list[k].empty()) {
        for (const char* l : fallback) addLine(k, l);
        util::log("%s missing or empty: using the built-in list (%zu models)", util::toUtf8(path).c_str(), g_list[k].size());
    }
    if (k == PEDS) {
        std::set<uint64_t> had;
        for (const Model& m : g_list[k]) had.insert(m.key);
        for (const char* l : kMorePeds) {
            const std::vector<std::string> p = util::split(l, '|');
            uint64_t key = p[2].empty() ? util::modelKey(p[1]) : strtoull(p[2].c_str(), nullptr, 16);
            if (!had.count(key)) addLine(k, l);
        }
    }
    for (const std::string& l : addons::dataLines(int(k))) addLine(k, l);  // categories of addons are "Addon: Category"
    g_next[k] = 0;
    g_checked[k] = g_accepted[k] = 0;
    g_calibrated[k] = false;
}
}  // namespace

void load() {
    loadKind(VEHICLES, L"vehicles.txt", kDefaultVehicles);
    loadKind(PEDS, L"peds.txt", kDefaultPeds);
}

std::vector<Model>& list(Kind k) { return g_list[k]; }
std::vector<Category>& categories(Kind k) { return g_cats[k]; }
int checked(Kind k) { return g_checked[k]; }
int accepted(Kind k) { return g_accepted[k]; }
bool validationDone() { return g_next[VEHICLES] >= g_list[VEHICLES].size() && g_next[PEDS] >= g_list[PEDS].size(); }

const Model* find(Kind k, uint64_t key) {
    for (const Model& m : g_list[k])
        if (m.key == key) return &m;
    return nullptr;
}

void validateSome(int budget) {
    if (!game::me().valid()) return;  // not in the world yet
    for (int k = 0; k < 2 && budget > 0; ++k) {
        Kind kind = Kind(k);
        if (!g_calibrated[k]) {
            bool ok = kind == VEHICLES ? game::modelIsVehicle(kKnownVehicle) : game::modelIsPed(kKnownPed);
            if (!ok) continue;  // the game can't answer yet; try again next frame
            g_calibrated[k] = true;
            util::log("model check calibrated for %s", kind == VEHICLES ? "vehicles" : "peds");
        }
        auto& lst = g_list[k];
        while (budget > 0 && g_next[k] < lst.size()) {
            Model& m = lst[g_next[k]++];
            --budget;
            if (m.state != 0) {  // 0.13.1: a model listed twice (or a boat listed under Boats too) counts as checked too, so
                ++g_checked[k];  // checked reaches listed (Diagnostics said 327 / 327 / 362 and looked unfinished)
                if (m.state > 0) ++g_accepted[k];
                continue;
            }
            bool ok = kind == VEHICLES ? game::modelIsVehicle(m.key) : game::modelIsPed(m.key);
            // Duplicates (same model in two categories) share the verdict.
            for (Model& o : lst)
                if (o.key == m.key) o.state = ok ? 1 : -1;
            ++g_checked[k];
            if (ok) ++g_accepted[k];
            if (ok && kind == VEHICLES && m.category != "Boats" && game::modelIsBoat(m.key)) {
                // The game says it's a boat: list it under Boats too.
                Model copy = m;
                copy.category = "Boats";
                lst.push_back(copy);
                g_cats[k][size_t(categoryIndex(kind, "Boats"))].items.push_back(int(lst.size() - 1));
            }
        }
    }
}

std::string vehicleName(const Model& m) {
    return i18n::name("vehicle", m.name, m.title.empty() ? prettyName(m.name) : m.title);
}
std::string vehicleName(uint64_t key) {
    for (const Model& m : g_list[VEHICLES])
        if (m.key == key && !m.title.empty()) return vehicleName(m);
    const Model* m = find(VEHICLES, key);
    return m ? vehicleName(*m) : std::string();
}

std::string prettyName(const std::string& name) {
    std::string out;
    bool cap = true;
    for (char c : name) {
        if (c == '_') { out += ' '; cap = true; continue; }
        out += cap && c >= 'a' && c <= 'z' ? char(c - 32) : c;
        cap = false;
    }
    return out;
}

}  // namespace models

