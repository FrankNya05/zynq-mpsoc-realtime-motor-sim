--------------------------------------------------------------------------------
-- tb_buck_axi.vhd - Projet GEI1093
-- Banc d'essai du bloc de registres AXI-Lite buck_axi.
--
-- Le banc joue le role du processeur (maitre AXI-Lite) : il ecrit et lit les
-- registres comme le feraient Xil_Out32 / Xil_In32, puis verifie :
--   T1  etat apres reset (NUM_PAS = 0, IA = 0)
--   T2  periodes : irq_10us toutes les 10 us, irq_mli toutes les 50 us, alignees
--   T3  RAPPORT : relecture, et application seulement au top_mli suivant
--   T4  IA / IL / NUM_PAS figes au top_10us, stables pendant tout le pas
--   T5  e : actif exactement au top_10us suivant l'ecriture de E_HAUT,
--       et lu par buck_coeur des le premier pas de 200 ns de la fenetre
--   T6  extension de signe : e negatif relu dans E_BAS / E_HAUT
--   T7  NUM_PAS multiple de 5 a chaque top_mli
--   T8  saturation de RAPPORT a 250 (255 et 1000)
--   T9  ecriture dans un registre en lecture seule : ignoree, reponse OKAY
-- Le banc affiche le nombre d'erreurs a la fin ; 0 erreur = bloc conforme.
-- VHDL-2008 (noms externes pour observer deux signaux internes).
--------------------------------------------------------------------------------
library IEEE;
use IEEE.STD_LOGIC_1164.ALL;
use IEEE.NUMERIC_STD.ALL;
use work.buck_coeffs_pkg.all;

entity tb_buck_axi is
end tb_buck_axi;

architecture sim of tb_buck_axi is

    constant T_CLK : time := 10 ns;

    -- Decalages des registres (docs/interfaces.md)
    constant A_IA_BAS  : std_logic_vector(4 downto 0) := "00000";  -- 0x00
    constant A_IA_HAUT : std_logic_vector(4 downto 0) := "00100";  -- 0x04
    constant A_E_BAS   : std_logic_vector(4 downto 0) := "01000";  -- 0x08
    constant A_E_HAUT  : std_logic_vector(4 downto 0) := "01100";  -- 0x0C
    constant A_RAPPORT : std_logic_vector(4 downto 0) := "10000";  -- 0x10
    constant A_NUM_PAS : std_logic_vector(4 downto 0) := "10100";  -- 0x14
    constant A_IL_BAS  : std_logic_vector(4 downto 0) := "11000";  -- 0x18
    constant A_IL_HAUT : std_logic_vector(4 downto 0) := "11100";  -- 0x1C

    signal clk     : std_logic := '0';
    signal resetn  : std_logic := '0';
    signal fin_sim : boolean   := false;

    -- Bus AXI-Lite
    signal awaddr  : std_logic_vector(4 downto 0)  := (others => '0');
    signal awprot  : std_logic_vector(2 downto 0)  := (others => '0');
    signal awvalid : std_logic := '0';
    signal awready : std_logic;
    signal wdata   : std_logic_vector(31 downto 0) := (others => '0');
    signal wstrb   : std_logic_vector(3 downto 0)  := (others => '1');
    signal wvalid  : std_logic := '0';
    signal wready  : std_logic;
    signal bresp   : std_logic_vector(1 downto 0);
    signal bvalid  : std_logic;
    signal bready  : std_logic := '0';
    signal araddr  : std_logic_vector(4 downto 0)  := (others => '0');
    signal arprot  : std_logic_vector(2 downto 0)  := (others => '0');
    signal arvalid : std_logic := '0';
    signal arready : std_logic;
    signal rdata   : std_logic_vector(31 downto 0);
    signal rresp   : std_logic_vector(1 downto 0);
    signal rvalid  : std_logic;
    signal rready  : std_logic := '0';

    -- Interruptions et sorties de mise au point
    signal irq_10us, irq_mli        : std_logic;
    signal dbg_x_il_neg, dbg_x_vc   : std_logic_vector(47 downto 0);
    signal dbg_x_ia                 : std_logic_vector(47 downto 0);
    signal dbg_sw_diode, dbg_gw     : std_logic;
    signal dbg_rapport              : std_logic_vector(7 downto 0);
    signal dbg_pret, dbg_top_200ns  : std_logic;

    signal nb_erreurs : natural := 0;

begin

    clk <= not clk after T_CLK / 2 when not fin_sim else '0';

    dut : entity work.buck_axi
        port map (
            s_axi_aclk    => clk,      s_axi_aresetn => resetn,
            s_axi_awaddr  => awaddr,   s_axi_awprot  => awprot,
            s_axi_awvalid => awvalid,  s_axi_awready => awready,
            s_axi_wdata   => wdata,    s_axi_wstrb   => wstrb,
            s_axi_wvalid  => wvalid,   s_axi_wready  => wready,
            s_axi_bresp   => bresp,    s_axi_bvalid  => bvalid,
            s_axi_bready  => bready,
            s_axi_araddr  => araddr,   s_axi_arprot  => arprot,
            s_axi_arvalid => arvalid,  s_axi_arready => arready,
            s_axi_rdata   => rdata,    s_axi_rresp   => rresp,
            s_axi_rvalid  => rvalid,   s_axi_rready  => rready,
            irq_10us      => irq_10us, irq_mli       => irq_mli,
            dbg_x_il_neg  => dbg_x_il_neg, dbg_x_vc  => dbg_x_vc,
            dbg_x_ia      => dbg_x_ia,  dbg_sw_diode => dbg_sw_diode,
            dbg_gw        => dbg_gw,    dbg_rapport  => dbg_rapport,
            dbg_pret      => dbg_pret,  dbg_top_200ns => dbg_top_200ns
        );

    ----------------------------------------------------------------------------
    -- Surveillance du protocole AXI (en continu)
    -- bvalid ne doit monter qu'apres un echange AW+W ; rvalid qu'apres un AR.
    ----------------------------------------------------------------------------
    process(clk)
        variable ech_w, ech_r : boolean := false;
        variable bv_av, rv_av : std_logic := '0';
    begin
        if rising_edge(clk) then
            if bvalid = '1' and bv_av = '0' and not ech_w then
                report "PROTOCOLE : bvalid leve sans echange AW+W prealable" severity error;
            end if;
            if rvalid = '1' and rv_av = '0' and not ech_r then
                report "PROTOCOLE : rvalid leve sans echange AR prealable" severity error;
            end if;
            ech_w := (awvalid = '1' and awready = '1' and wvalid = '1' and wready = '1');
            ech_r := (arvalid = '1' and arready = '1');
            bv_av := bvalid;
            rv_av := rvalid;
        end if;
    end process;

    ----------------------------------------------------------------------------
    -- Scenario principal
    ----------------------------------------------------------------------------
    process
        -- Deux signaux internes observes (VHDL-2008, noms externes)
        alias e_eff is << signal .tb_buck_axi.dut.s_e_eff : t_etat >>;
        alias e_r   is << signal .tb_buck_axi.dut.u_buck.u_coeur.e_r : t_etat >>;

        variable v_bresp   : std_logic_vector(1 downto 0);
        variable v_lu      : std_logic_vector(31 downto 0);
        variable v_bas     : std_logic_vector(31 downto 0);
        variable v_haut    : std_logic_vector(31 downto 0);
        variable v_ia_att  : t_etat;
        variable v_il_att  : t_etat;
        variable v_ia_lu   : t_etat;
        variable v_np      : unsigned(31 downto 0);
        variable v_np_prec : unsigned(31 downto 0);
        variable t_10us_1  : time;
        variable t_10us_2  : time;
        variable t_mli_1   : time;
        variable t_mli_2   : time;
        variable e_ancien  : t_etat;
        variable e_neuf    : t_etat;

        procedure verifier(cond : boolean; msg : string) is
        begin
            if not cond then
                report "ERREUR : " & msg severity error;
                nb_erreurs <= nb_erreurs + 1;
                wait for 0 ns;
            end if;
        end procedure;

        -- Ecriture AXI-Lite, comme Xil_Out32(base + adr, donnee)
        procedure axi_ecrire(adr : std_logic_vector(4 downto 0);
                             donnee : std_logic_vector(31 downto 0);
                             variable resp : out std_logic_vector(1 downto 0)) is
        begin
            wait until rising_edge(clk);
            awaddr  <= adr;   wdata  <= donnee;
            awvalid <= '1';   wvalid <= '1';
            bready  <= '1';
            loop
                wait until rising_edge(clk);
                exit when awready = '1' and wready = '1';   -- echange a ce front
            end loop;
            awvalid <= '0';   wvalid <= '0';
            loop
                wait until rising_edge(clk);
                exit when bvalid = '1';                     -- reponse prise a ce front
            end loop;
            resp   := bresp;
            bready <= '0';
        end procedure;

        -- Lecture AXI-Lite, comme Xil_In32(base + adr)
        procedure axi_lire(adr : std_logic_vector(4 downto 0);
                           variable donnee : out std_logic_vector(31 downto 0)) is
        begin
            wait until rising_edge(clk);
            araddr  <= adr;
            arvalid <= '1';
            rready  <= '1';
            loop
                wait until rising_edge(clk);
                exit when arready = '1';
            end loop;
            arvalid <= '0';
            loop
                wait until rising_edge(clk);
                exit when rvalid = '1';
            end loop;
            donnee := rdata;
            verifier(rresp = "00", "rresp different de OKAY");
            rready <= '0';
        end procedure;

        -- Attend le coup d'horloge ou irq vaut '1' (on se reveille sur son front de fin)
        procedure attendre_top_10us is
        begin
            loop
                wait until rising_edge(clk);
                exit when irq_10us = '1';
            end loop;
        end procedure;

        procedure attendre_top_mli is
        begin
            loop
                wait until rising_edge(clk);
                exit when irq_mli = '1';
            end loop;
        end procedure;

        function lire48(haut, bas : std_logic_vector(31 downto 0)) return t_etat is
        begin
            return signed(haut(15 downto 0) & bas);
        end function;

    begin
        ------------------------------------------------------------------ T1
        resetn <= '0';
        wait for 100 ns;
        wait until rising_edge(clk);
        resetn <= '1';
        axi_lire(A_NUM_PAS, v_lu);
        verifier(unsigned(v_lu) = 0, "T1 NUM_PAS different de 0 apres reset");
        axi_lire(A_IA_BAS, v_lu);
        verifier(unsigned(v_lu) = 0, "T1 IA_BAS different de 0 apres reset");
        report "T1 termine (etat apres reset)";

        ------------------------------------------------------------------ T2
        attendre_top_10us;  t_10us_1 := now;
        attendre_top_10us;  t_10us_2 := now;
        verifier(t_10us_2 - t_10us_1 = 10 us, "T2 periode de irq_10us differente de 10 us");
        attendre_top_mli;   t_mli_1 := now;
        verifier(irq_10us = '1', "T2 irq_mli non aligne sur irq_10us");
        attendre_top_mli;   t_mli_2 := now;
        verifier(t_mli_2 - t_mli_1 = 50 us, "T2 periode de irq_mli differente de 50 us");
        report "T2 termine (periodes 10 us et 50 us, alignement)";

        ------------------------------------------------------------------ T3
        -- Ecriture au milieu d'une periode MLI : rien ne change avant le top_mli
        wait for 20 us;
        axi_ecrire(A_RAPPORT, x"0000007D", v_bresp);          -- 125
        verifier(v_bresp = "00", "T3 bresp different de OKAY");
        axi_lire(A_RAPPORT, v_lu);
        verifier(unsigned(v_lu) = 125, "T3 relecture de RAPPORT differente de 125");
        verifier(unsigned(dbg_rapport) = 0, "T3 rapport applique avant le top_mli");
        loop
            wait until rising_edge(clk);
            if irq_mli = '1' then
                verifier(unsigned(dbg_rapport) = 125,
                         "T3 rapport non applique pendant le coup du top_mli");
                exit;
            else
                verifier(unsigned(dbg_rapport) = 0, "T3 rapport applique avant le top_mli");
            end if;
        end loop;
        report "T3 termine (RAPPORT applique au top_mli suivant)";

        ------------------------------------------------------------------ T4
        -- Le buck demarre (rapport 125) : les etats bougent a chaque pas de 200 ns
        for k in 1 to 3 loop
            attendre_top_10us;
            -- valeurs du modele pendant le coup du top (= valeurs a figer)
            v_ia_att := signed(dbg_x_ia);
            v_il_att := signed(dbg_x_il_neg);
            axi_lire(A_NUM_PAS, v_lu);  v_np := unsigned(v_lu);
            axi_lire(A_IA_BAS, v_bas);  axi_lire(A_IA_HAUT, v_haut);
            v_ia_lu := lire48(v_haut, v_bas);
            verifier(v_ia_lu = v_ia_att, "T4 IA lu different de ia au top_10us");
            verifier(v_haut = std_logic_vector(resize(v_ia_att(47 downto 32), 32)),
                     "T4 IA_HAUT mal etendu en signe");
            axi_lire(A_IL_BAS, v_bas);  axi_lire(A_IL_HAUT, v_haut);
            verifier(lire48(v_haut, v_bas) = v_il_att, "T4 IL lu different de -iL au top_10us");
            verifier(v_haut = std_logic_vector(resize(v_il_att(47 downto 32), 32)),
                     "T4 IL_HAUT mal etendu en signe");
            if k > 1 then
                verifier(v_np = v_np_prec + 1, "T4 NUM_PAS n'augmente pas de 1 par pas");
            end if;
            v_np_prec := v_np;
            -- 6 us plus tard, toujours dans le meme pas : le modele a change,
            -- les registres non
            wait for 6 us;
            verifier(signed(dbg_x_ia) /= v_ia_att, "T4 le modele ne bouge pas (essai inutile)");
            axi_lire(A_IA_BAS, v_bas);  axi_lire(A_IA_HAUT, v_haut);
            verifier(lire48(v_haut, v_bas) = v_ia_att, "T4 IA a change pendant le pas");
            axi_lire(A_NUM_PAS, v_lu);
            verifier(unsigned(v_lu) = v_np, "T4 NUM_PAS a change pendant le pas");
        end loop;
        verifier(v_il_att < 0, "T4 -iL devrait etre negatif (iL > 0 avec rapport 125)");
        report "T4 termine (IA, IL, NUM_PAS figes au top_10us)";

        ------------------------------------------------------------------ T5
        -- e = 40 V ecrit en milieu de pas ; actif exactement au top_10us suivant
        attendre_top_10us;
        wait for 2 us;
        e_ancien := e_eff;
        e_neuf   := to_signed(40, 16) & to_signed(0, 32);        -- 40,0 V en Q16.32
        axi_ecrire(A_E_BAS,  std_logic_vector(e_neuf(31 downto 0)), v_bresp);
        verifier(e_eff = e_ancien, "T5 e change apres E_BAS seul");
        axi_ecrire(A_E_HAUT, std_logic_vector(resize(e_neuf(47 downto 32), 32)), v_bresp);
        verifier(e_eff = e_ancien, "T5 e actif avant le top_10us");
        loop
            wait until rising_edge(clk);
            if irq_10us = '1' then
                -- coup du top : buck_coeur lit e a ce front, il doit deja voir 40 V
                verifier(e_eff = e_neuf, "T5 e pas encore actif pendant le coup du top_10us");
                exit;
            else
                verifier(e_eff = e_ancien, "T5 e actif avant le top_10us");
            end if;
        end loop;
        wait for 1 ns;
        verifier(e_r = e_neuf, "T5 buck_coeur n'a pas lu le nouveau e au premier pas");
        wait for 3 us;
        verifier(e_eff = e_neuf, "T5 e n'est pas reste actif");
        axi_lire(A_E_BAS, v_bas);  axi_lire(A_E_HAUT, v_haut);
        verifier(lire48(v_haut, v_bas) = e_neuf, "T5 relecture de E differente");
        report "T5 termine (e actif au top_10us suivant, lu au premier pas de 200 ns)";

        ------------------------------------------------------------------ T6
        -- e = -12,5 V : E_HAUT relu doit valoir 0xFFFFFFF3, E_BAS 0x80000000
        e_neuf := to_signed(-13, 16) & signed'(x"80000000");     -- -12,5 V en Q16.32
        axi_ecrire(A_E_BAS,  std_logic_vector(e_neuf(31 downto 0)), v_bresp);
        axi_ecrire(A_E_HAUT, std_logic_vector(resize(e_neuf(47 downto 32), 32)), v_bresp);
        axi_lire(A_E_HAUT, v_haut);
        verifier(v_haut = x"FFFFFFF3", "T6 E_HAUT negatif mal etendu en signe");
        axi_lire(A_E_BAS, v_bas);
        verifier(v_bas = x"80000000", "T6 E_BAS relu different");
        -- retour a e = 40 V pour la suite
        e_neuf := to_signed(40, 16) & to_signed(0, 32);
        axi_ecrire(A_E_BAS,  std_logic_vector(e_neuf(31 downto 0)), v_bresp);
        axi_ecrire(A_E_HAUT, std_logic_vector(resize(e_neuf(47 downto 32), 32)), v_bresp);
        report "T6 termine (extension de signe sur valeur negative)";

        ------------------------------------------------------------------ T7
        for k in 1 to 2 loop
            attendre_top_mli;
            axi_lire(A_NUM_PAS, v_lu);
            verifier(unsigned(v_lu) mod 5 = 0, "T7 NUM_PAS pas multiple de 5 au top_mli");
            verifier(unsigned(v_lu) /= 0, "T7 NUM_PAS nul au top_mli");
            report "T7 NUM_PAS au top_mli = " & integer'image(to_integer(unsigned(v_lu)));
        end loop;
        report "T7 termine (NUM_PAS multiple de 5 au top_mli)";

        ------------------------------------------------------------------ T8
        axi_ecrire(A_RAPPORT, x"000000FF", v_bresp);          -- 255
        axi_lire(A_RAPPORT, v_lu);
        verifier(unsigned(v_lu) = 250, "T8 RAPPORT 255 non sature a 250");
        axi_ecrire(A_RAPPORT, x"000003E8", v_bresp);          -- 1000
        axi_lire(A_RAPPORT, v_lu);
        verifier(unsigned(v_lu) = 250, "T8 RAPPORT 1000 non sature a 250 (troncature ?)");
        attendre_top_mli;
        verifier(unsigned(dbg_rapport) = 250, "T8 rapport applique different de 250");
        report "T8 termine (saturation de RAPPORT a 250)";

        ------------------------------------------------------------------ T9
        attendre_top_10us;
        axi_lire(A_IA_BAS, v_bas);
        axi_ecrire(A_IA_BAS, x"DEADBEEF", v_bresp);
        verifier(v_bresp = "00", "T9 bresp different de OKAY sur registre en lecture seule");
        axi_lire(A_IA_BAS, v_lu);
        verifier(v_lu = v_bas, "T9 ecriture dans IA_BAS non ignoree");
        report "T9 termine (registre en lecture seule protege)";

        ------------------------------------------------------------------ Bilan
        wait for 0 ns;
        if nb_erreurs = 0 then
            report "BILAN tb_buck_axi : 0 erreur, bloc conforme" severity note;
        else
            report "BILAN tb_buck_axi : " & integer'image(nb_erreurs) & " erreur(s)"
                severity failure;
        end if;
        fin_sim <= true;
        wait;
    end process;

end sim;
