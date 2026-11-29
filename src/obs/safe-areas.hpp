/******************************************************************************
    Copyright (C) 2014 by Hugh Bailey <obs.jim@gmail.com>

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 2 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <http://www.gnu.org/licenses/>.
******************************************************************************/

#pragma once

// OBS adapter: the safe-area guides drawn over a preview (Rec. ITU-R BT.1848-1 / EBU R 95), with OBS's graphics.
// Free of libobs headers: gs_vertbuffer_t is OBS's struct gs_vertex_buffer.

struct gs_vertex_buffer;
typedef struct gs_vertex_buffer gs_vertbuffer_t;

namespace fiji::obs {

// Inside obs_enter_graphics() is done here; free the buffers with gs_vertexbuffer_destroy in graphics.
void InitSafeAreas(gs_vertbuffer_t **actionSafeMargin, gs_vertbuffer_t **graphicsSafeMargin, gs_vertbuffer_t **fourByThreeSafeMargin,
		   gs_vertbuffer_t **leftLine, gs_vertbuffer_t **topLine, gs_vertbuffer_t **rightLine);
// Draws one of them, scaled to cx by cy (in a draw callback).
void RenderSafeAreas(gs_vertbuffer_t *vb, int cx, int cy);

} // namespace fiji::obs
