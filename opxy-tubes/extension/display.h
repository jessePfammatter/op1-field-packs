// The tubes page's screen: six tube glows (nodes 0-5) shaded from an eight-step palette, and the header values.
#pragma once
#include <opxy/draw.hpp>
namespace opxy { namespace extensions { namespace tubes {
using Frame = draw::Frame<0, 0, 2, 0, 8>;
struct DisplayState { u32 shade; u32 started; };
void display_reset(DisplayState&);
void display(DisplayState&, const draw::Input&, Frame&);
}}}
