module sim(input wire clk,rst,wbr,ld,color_in,input wire signed[15:0] adc,input wire [31:0] inc,inc_c,
 input wire [2:0] sid,input wire [5:0] tune,input wire tv,input wire[3:0] gain,output wire [31:0] incw, output wire [7:0] lev, output wire [23:0] pcm, output wire wv,output wire[31:0] al,ar,bl,br,output wire[15:0] slips);
 wire yv,rv,cv;wire signed [17:0] yi,yq,ci,cq;
 wire signed [23:0] ri,rq;
 wire yv_fast;wire [7:0] yy;
 scope_ddc yf(.gain(gain),.yv(yv_fast),.y(yy),.clk(clk),.rst(rst),.clr(wbr),.ce(1'b1),.adc(adc),.inc(inc),.d(9'd4),
  .dv(rv),.i_out(ri),.q_out(rq),.tv_ce(yv),.tv_i(yi),.tv_q(yq));
 ddc #(.R(168),.G(37)) cf(.clk(clk),.rst(rst),.ce(1'b1),.adc(adc),.inc(inc_c),.cv(cv),.ci_out(ci),.cq_out(cq));
 wire ov;
 wire signed [19:0] oi,oq;
 always @(posedge clk)if(!rst&&cv!=yv)$fatal;
 pal_ref u_ref(.clk(clk),.rst(rst),.color(1'b1),.v(cv),.yi(yi),.yq(yq),.ci(ci),.cq(cq),.ov(ov),.oi(oi),.oq(oq));
 tv_tune snd_nco(.clk(clk),.tv(tv),.sid(sid),.tune(tune),.inc_sc(inc),.inc_rx(inc_c),.inc(incw));
 wfm_rx u_wfm (.clk(clk),.rst(rst),.ce(1'b1),.adc(adc),.inc(incw),.dv(wv),.audio(pcm),.lvl24(),.lvl8(lev),.rd_v(),.rd_i(),.rd_q());
 atv_luma y(.yv(yv_fast),.y(yy),.snd(sid!=0),.wa(pcm),.wl8(lev),.clk(clk),.rst(wbr),.ld(ld),.sv(yv),.si(yi),.sq(yq),.gain(gain),
 .rs_v(rv),.rs_i(ri),.rs_q(rq),.color({1'b0,color_in}),.cs_v(ov),.cs_i(oi),.cs_q(oq),
 .al(al),.ar(ar),.bl(bl),.br(br),.slips(slips));
endmodule
