--------------------------------------------------------------------------------
-- tb_base_temps.vhd
-- Banc d'essai de base_temps : verifie automatiquement
--   - la periode de chaque impulsion (200 ns, 10 us, 50 us)
--   - la largeur de chaque impulsion (une periode d'horloge)
--   - l'alignement : top_10us et top_mli tombent toujours sur un top_200ns
--   - la plage de cpt_mli (0 a 249) et sa remise a 0 sur top_mli
-- La simulation s'arrete seule apres 200 us et affiche un bilan.
--------------------------------------------------------------------------------
library IEEE;
use IEEE.STD_LOGIC_1164.ALL;
use IEEE.NUMERIC_STD.ALL;

entity tb_base_temps is
end tb_base_temps;

architecture sim of tb_base_temps is

    constant T_CLK : time := 10 ns;   -- 100 MHz

    signal clk       : std_logic := '0';
    signal resetn    : std_logic := '0';
    signal top_200ns : std_logic;
    signal top_10us  : std_logic;
    signal top_mli   : std_logic;
    signal cpt_mli   : unsigned(7 downto 0);

    signal fini      : boolean := false;

begin

    -- Bloc teste
    dut : entity work.base_temps
        port map (
            clk       => clk,
            resetn    => resetn,
            top_200ns => top_200ns,
            top_10us  => top_10us,
            top_mli   => top_mli,
            cpt_mli   => cpt_mli
        );

    -- Horloge de 100 MHz, arretee a la fin de l'essai
    horloge : process
    begin
        while not fini loop
            clk <= '0'; wait for T_CLK / 2;
            clk <= '1'; wait for T_CLK / 2;
        end loop;
        wait;
    end process;

    -- Reset maintenu 100 ns, puis essai de 200 us
    stimulus : process
    begin
        resetn <= '0';
        wait for 100 ns;
        wait until rising_edge(clk);
        resetn <= '1';
        wait for 200 us;
        fini <= true;
        wait;
    end process;

    -- Verifications, faites a chaque front montant de l'horloge
    verif : process
        variable t_200, t_10, t_mli : time    := 0 ns;
        variable n_200, n_10, n_mli : natural := 0;
        variable prec_200, prec_10, prec_mli : std_logic := '0';
        variable erreurs : natural := 0;
    begin
        wait until rising_edge(clk);

        if fini then
            report "BILAN : " & integer'image(n_200) & " tops 200 ns, "
                 & integer'image(n_10)  & " tops 10 us, "
                 & integer'image(n_mli) & " tops MLI, "
                 & integer'image(erreurs) & " erreur(s)";
            wait;
        end if;

        if resetn = '1' then

            -- Largeur : jamais deux coups d'horloge consecutifs a '1'
            if (top_200ns = '1' and prec_200 = '1') or
               (top_10us  = '1' and prec_10  = '1') or
               (top_mli   = '1' and prec_mli = '1') then
                report "Impulsion plus large qu'une periode d'horloge" severity error;
                erreurs := erreurs + 1;
            end if;

            -- Periode de top_200ns
            if top_200ns = '1' then
                if n_200 > 0 and (now - t_200) /= 200 ns then
                    report "Periode top_200ns incorrecte : " & time'image(now - t_200) severity error;
                    erreurs := erreurs + 1;
                end if;
                t_200 := now;  n_200 := n_200 + 1;
            end if;

            -- Periode et alignement de top_10us
            if top_10us = '1' then
                if top_200ns /= '1' then
                    report "top_10us non aligne sur top_200ns" severity error;
                    erreurs := erreurs + 1;
                end if;
                if n_10 > 0 and (now - t_10) /= 10 us then
                    report "Periode top_10us incorrecte : " & time'image(now - t_10) severity error;
                    erreurs := erreurs + 1;
                end if;
                t_10 := now;  n_10 := n_10 + 1;
            end if;

            -- Periode et alignement de top_mli, remise a 0 de cpt_mli
            if top_mli = '1' then
                if top_200ns /= '1' then
                    report "top_mli non aligne sur top_200ns" severity error;
                    erreurs := erreurs + 1;
                end if;
                if cpt_mli /= 0 then
                    report "cpt_mli different de 0 sur top_mli" severity error;
                    erreurs := erreurs + 1;
                end if;
                if n_mli > 0 and (now - t_mli) /= 50 us then
                    report "Periode top_mli incorrecte : " & time'image(now - t_mli) severity error;
                    erreurs := erreurs + 1;
                end if;
                t_mli := now;  n_mli := n_mli + 1;
            end if;

            -- Plage de cpt_mli
            if cpt_mli > 249 then
                report "cpt_mli hors plage" severity error;
                erreurs := erreurs + 1;
            end if;

        end if;

        prec_200 := top_200ns;  prec_10 := top_10us;  prec_mli := top_mli;
    end process;

end sim;
