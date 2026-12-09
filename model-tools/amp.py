"""amp.py: the network the pack runs, a GRU with Volume as its second input and the dry sound added back, for torch."""
import torch.nn as nn
import torch


def vnorm(v):
    """Volume 3..10 -> the network's 0..1 (the pack's knob does the same)."""
    return (v - 3) / 7.0


def vkey(v):
    return 'y' + ('%g' % v).replace('.', '_')


class Amp(nn.Module):
    def __init__(s, h):
        super().__init__(); s.rnn = nn.GRU(2, h, batch_first=True); s.out = nn.Linear(h, 1)

    def forward(s, xin, vol, h0=None):
        c = torch.cat([xin, vol.expand_as(xin)], -1)
        o, h = s.rnn(c, h0); return s.out(o) + xin, h                # the skip: the dry sound plus what the amp adds


def load(path):
    sd = torch.load(path, map_location='cpu'); m = Amp(sd['rnn.weight_hh_l0'].shape[1]); m.load_state_dict(sd); m.eval()
    return m
